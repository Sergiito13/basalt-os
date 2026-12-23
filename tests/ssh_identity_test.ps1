$ErrorActionPreference = 'Stop'
$tool = Join-Path (Split-Path $PSScriptRoot) 'tools\basalt-ssh-identity.ps1'
$keygen = Join-Path ([Environment]::SystemDirectory) 'OpenSSH\ssh-keygen.exe'
$temp = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$root = Join-Path $temp ('basalt-ssh-test-' + [guid]::NewGuid().ToString('N'))
$profile = Join-Path $root 'profile'
$utf8 = [Text.UTF8Encoding]::new($false)
$null = [IO.Directory]::CreateDirectory($root)
function Check([bool]$Condition,[string]$Label) {
    if (-not $Condition) { throw "FAIL: $Label" }
    "PASS: $Label"
}
function Expect-Failure([scriptblock]$Run,[string]$Message) {
    $caught = $null
    try { $null = & $Run } catch { $caught=$_.Exception.Message }
    Check ($caught -like "*$Message*") $Message
}
# Hosted runners can create files with the Administrators group as their
# default owner. Normalize only this disposable fixture to the running SID;
# the production ownership and private ACL checks remain unchanged.
function Set-FixtureOwner([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force
    if (-not $item.FullName.StartsWith($root + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase) -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Unexpected fixture ownership target.'
    }
    $sid = [Security.Principal.WindowsIdentity]::GetCurrent().User
    $acl = [IO.FileSystemAclExtensions]::GetAccessControl($item,
        [Security.AccessControl.AccessControlSections]::Owner)
    if ($acl.GetOwner([Security.Principal.SecurityIdentifier]) -ne $sid) {
        $acl.SetOwner($sid)
        [IO.FileSystemAclExtensions]::SetAccessControl($item,$acl)
    }
}
function Test-Key([string]$File, [bool]$Encrypted) {
    $cmd = [Diagnostics.ProcessStartInfo]::new($keygen)
    $cmd.UseShellExecute = $false
    $cmd.CreateNoWindow = $true
    $secret = if ($Encrypted) { 'synthetic-only-fixture' } else { '' }
    foreach ($arg in '-q','-t','ed25519','-a','16','-Z','aes256-ctr','-N',$secret,'-f',$File) {
        $cmd.ArgumentList.Add($arg)
    }
    $process = [Diagnostics.Process]::Start($cmd)
    try { $process.WaitForExit(); if ($process.ExitCode) { throw 'Fixture key generation failed.' } }
    finally { $process.Dispose() }
}
try {
    $one = 'key-' + ('1' * 32)
    $two = 'key-' + ('2' * 32)
    $clear = 'key-' + ('3' * 32)
    $null = [IO.Directory]::CreateDirectory($profile)
    Set-FixtureOwner $profile
    foreach ($slot in $one,$two,$clear) {
        $dir = Join-Path $profile $slot
        $null = [IO.Directory]::CreateDirectory($dir)
        Set-FixtureOwner $dir
        $key = Join-Path $dir 'id_ed25519'
        Test-Key $key ($slot -ne $clear)
        Set-FixtureOwner $key
    }
    $null = & $tool ActivateKey -Identity $one -ProfileDirectory $profile
    $public = & $tool ShowPublic -ProfileDirectory $profile
    Check ($public -cmatch '^ssh-ed25519 [A-Za-z0-9+/]{68}$') 'public key only'
    Expect-Failure { & $tool ActivateKey -Identity $clear -ProfileDirectory $profile } 'frase de paso'
    Check ((& $tool ShowPublic -ProfileDirectory $profile) -ceq $public) 'plaintext rejection preserves active key'
    $null = & $tool ActivateKey -Identity $two -ProfileDirectory $profile
    Check ((& $tool ShowPublic -ProfileDirectory $profile) -cne $public) 'atomic rotation switches key'
    Check ((& $tool ShowPublic -Identity $one -ProfileDirectory $profile) -ceq $public) 'previous identity is retained'
    Expect-Failure { & $tool ActivateKey -Identity '..\elsewhere' -ProfileDirectory $profile } 'Identificador'
    $pub1 = Join-Path (Join-Path $profile $one) 'id_ed25519.pub'
    $pub2 = Join-Path (Join-Path $profile $two) 'id_ed25519.pub'
    $fp1 = ((& $keygen -l -E sha256 -f $pub1) -split '\s+')[1]
    $fp2 = ((& $keygen -l -E sha256 -f $pub2) -split '\s+')[1]
    $ip = '127.0.0.1'
    $hostsFile = Join-Path $profile 'known_hosts'
    Expect-Failure { & $tool TrustHost -Address $ip -PublicKeyFile $pub1 -Fingerprint $fp2 -ProfileDirectory $profile } 'huella no coincide'
    Check (!(Test-Path -LiteralPath $hostsFile)) 'mismatch writes nothing'
    $null = & $tool TrustHost -Address $ip -Port 2222 -PublicKeyFile $pub1 -Fingerprint $fp1 -ProfileDirectory $profile
    $same = Get-FileHash -LiteralPath $hostsFile
    $null = & $tool TrustHost -Address $ip -Port 2222 -PublicKeyFile $pub1 -Fingerprint $fp1 -ProfileDirectory $profile
    Check ((Get-FileHash -LiteralPath $hostsFile).Hash -eq $same.Hash) 'same pin is idempotent'
    Expect-Failure { & $tool TrustHost -Address $ip -Port 2222 -PublicKeyFile $pub2 -Fingerprint $fp2 -ProfileDirectory $profile } 'otra huella'
    $null = & $tool TrustHost -Address $ip -PublicKeyFile $pub1 -Fingerprint $fp1 -ProfileDirectory $profile
    $null = & $tool ReplaceHost -Address $ip -Port 2222 -PublicKeyFile $pub2 -Fingerprint $fp2 -ProfileDirectory $profile
    $entries = @(& $tool ListHosts -ProfileDirectory $profile)
    Check ($entries.Count -eq 2) 'ports have independent pins'
    $rotated = $entries | Where-Object { $_.Endpoint -ceq '[127.0.0.1]:2222' }
    Check ($rotated.Fingerprint -ceq $fp2) 'pin only changes on explicit replace'
    Expect-Failure { & $tool RemoveHost -Address $ip -Port 2222 -Fingerprint $fp1 -ProfileDirectory $profile } 'No coincide'
    $null = & $tool RemoveHost -Address $ip -Port 2222 -Fingerprint $fp2 -ProfileDirectory $profile
    $left = @(& $tool ListHosts -ProfileDirectory $profile)
    Check ($left.Count -eq 1 -and $left[0].Endpoint -ceq '127.0.0.1') 'removal preserves the other port'
    [IO.File]::AppendAllText($hostsFile,('not-a-managed-entry'+[Environment]::NewLine),$utf8)
    $hash = (Get-FileHash -LiteralPath $hostsFile).Hash
    Expect-Failure { & $tool TrustHost -Address $ip -PublicKeyFile $pub1 -Fingerprint $fp1 -ProfileDirectory $profile } 'no administradas'
    Check ((Get-FileHash -LiteralPath $hostsFile).Hash -eq $hash) 'unmanaged entries are preserved on failure'
} finally {
    if ((Resolve-Path -LiteralPath $root).Path -ne $root -or
        ((Get-Item -LiteralPath $root).Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        -not $root.StartsWith([IO.Path]::Combine($temp,'basalt-ssh-test-'),[StringComparison]::OrdinalIgnoreCase)) {
        throw 'Unexpected fixture path; cleanup aborted.'
    }
    Remove-Item -LiteralPath $root -Recurse -Force
}
