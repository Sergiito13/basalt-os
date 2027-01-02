# ADV SDK security baseline

Candidate for review: **ESP-IDF v5.5.7**, stable bugfix release of the 5.5
maintenance branch, published 16 December 2026. No major/minor migration.

## Verified provenance

- [Official signed release](https://github.com/espressif/esp-idf/releases/tag/v5.5.7), tag commit 90072eb.
- [Official Docker Hub image details](https://hub.docker.com/layers/espressif/idf/v5.5.7/images/sha256-0c586ef0d297a8f38ff30a7e43916173599c185733d1300c32fe4ed3d2078e6b).
- Index digest: `sha256:aa17bee083eb2dddc80b9e42303da1b37c2339cec539fcb38ebf32c5c3e5cafe`.
- Linux/amd64 manifest digest: `sha256:0c586ef0d297a8f38ff30a7e43916173599c185733d1300c32fe4ed3d2078e6b`.

On 2027-01-02 the public Docker Registry v2 manifest for
`espressif/idf:v5.5.7` was retrieved (1,609 bytes, OCI index), not any layer.
Its SHA-256 was calculated and matched the response Docker-Content-Digest
header and Docker Hub index. The index's linux/amd64 entry matched the
official platform manifest. The canonical declarative pin is `firmware/cardputer-adv/sdk-pin.json`.
Its exact five fields contain only schema/version, official repository and the
two immutable digests; no scripts, arguments or executable configuration.
CI and the bench guide use `tools/read-sdk-pin.py`, which validates the
bounded UTF-8 JSON, rejects duplicate or unknown keys and prints only
the registry reference. Studio can read the same schema without executing
repository code. The regression test locks the verified version/digests
and checks their documentation. CI retains read-only checkout, disposable container, no
repull/network during build and component manager disabled. No image or
SDK is downloaded or installed merely to review the change.

## Security scope

- [GHSA-ch63-jxm5-vmvf/CVE-2026-113783](https://github.com/espressif/esp-idf/security/advisories/GHSA-ch63-jxm5-vmvf):
  fixed in 5.5.6, affecting prior 5.5 releases when multiple addresses are
  cached per host. The old project used the upstream default of one, not a
  demonstrated vulnerable configuration. Explicitly pin
  `CONFIG_LWIP_DNS_MAX_HOST_IP=1` for defense in depth. This caps returned
  addresses per hostname, not the number of different hostnames cached.
- The [5.5.6 release](https://github.com/espressif/esp-idf/releases/tag/v5.5.6)
  also includes Wi-Fi supplicant security fixes; 5.5.7 fixes forged
  protected broadcast deauthentication handling, relevant to station mode.
  Its BIP replay-counter interoperability change requires on-device WPA2/WPA3/OWE testing.
- [BLE Mesh GATT](https://github.com/espressif/esp-idf/security/advisories/GHSA-rjvf-fxv5-x87j)
  and [OpenThread Border Router](https://github.com/espressif/esp-idf/security/advisories/GHSA-c26h-gm53-qg83)
  fixes are included in this branch of ESP-IDF; BasaltOS declares NimBLE
  passive observer only, no Mesh or Thread Border Router.
- [DHCP server parser](https://github.com/espressif/esp-idf/security/advisories/GHSA-g764-gwc3-75m5)
  was corrected in 5.5.5; our Wi-Fi provider is STA (DHCP client), not SoftAP/server.
  Classic Bluetooth/A2DP/AVRCP advisories do not describe the configured NimBLE
  observer. No general claim of zero vulnerabilities or complete runtime
  reachability assessment is made.

Enable `CONFIG_COMPILER_STACK_CHECK_MODE_STRONG=y`, the SDK's
strong compiler canaries, to detect some stack corruption. This does
not prevent all memory corruption and can increase code/stack usage;
the generated sdkconfig and exact SDK version are enforced in the
firmware and build script. See the [5.5.7 configuration reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/api-reference/kconfig-reference.html).
Existing application slot and profile constraints remain unchanged.
No secure boot/eFuses, NVS encryption, new permissions, services,
hardware changes or flashing are introduced by this baseline.

## Compatibility and validation

- Verified relevant upstream source semantics: [FatFs VFS open/rename](https://github.com/espressif/esp-idf/blob/v5.5.7/components/fatfs/vfs/vfs_fat.c)
  still maps exclusive create to FA_CREATE_NEW and delegates to f_rename;
  [FatFs core](https://raw.githubusercontent.com/espressif/esp-idf/v5.5.7/components/fatfs/src/ff.c)
  rejects collisions with another object; [ESP-NETIF](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_netif/lwip/esp_netif_lwip.c)
  still allows repeated initialization. This is source review, not physical FAT durability.
- Local evidence: 10/10 SDK guard tests, 6/6 existing app-budget tests,
  2/2 metrics and 6/6 architecture tests, architecture checker and Bash syntax.
  Host syntax checks with synthetic SDK headers accept the exact version
  and reject the older SDK, missing/disabled stack protection and missing/
  multiple DNS addresses (6/6 cases). These are not firmware builds.
- Local tests cover pin/version coherence and rejection of missing, weakened,
  duplicate or conflicting settings. Each ADV CI profile checks generated
  configuration, exact compiled SDK and application headroom. The real three
  ESP-IDF builds, heap/stack cost, link behavior and physical tests remain pending.
- **BasaltOS Studio:** its currently published build plan uses
  `espressif/idf:v5.5.4` (src/build/buildPlan.ts). It will not be able to
  compile this strict 5.5.7 firmware until Studio has an independently reviewed
  pin update, and the correct local image is available. The host simulator,
  protocol and existing firmware package format are not changed here.
  No Studio repository files are modified in this change.
