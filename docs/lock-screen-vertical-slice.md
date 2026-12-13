# Lock-screen vertical slice

`basalt_preview` is a native Windows desktop prototype. The shared renderer draws a 240 × 135 RGB565 frame with the original 16-color Teide wallpaper. Win32 GDI displays it at 720 × 405 with 3× nearest-neighbor scaling. The clock and date use Windows local time, with Spanish date abbreviations. Wi-Fi and Bluetooth are drawn in an inactive style and battery is marked unknown. They are static placeholders.

## Build and run

Use the existing portable tools from a PowerShell session. The PATH change applies to this process and its children.

```powershell
$tools = 'C:/Users/sergi/dev-tools/nexus-pocket'
$env:Path = "$tools/cmake-v4.5.1/cmake-4.5.1-windows-x86_64/bin;$tools/llvm-mingw-20261202/llvm-mingw-20261202-ucrt-x86_64/bin;$tools/ninja-v1.13.2;$env:Path"
cmake -S . -B build/lock-preview -G Ninja -DCMAKE_CXX_COMPILER=clang++
cmake --build build/lock-preview
ctest --test-dir build/lock-preview --output-on-failure
.\build\lock-preview\simulator\basalt_preview.exe
```

The `basalt_simulator` console target runs separately. On Linux, the normal CMake build includes the portable core, console simulator and renderer tests. The Win32 preview is built only on Windows. Set `-DBASALT_BUILD_PIXEL_UI=OFF` to build and test just the core and console while working without the UI files.

## Controls

- On the first run, choose a password and re-enter it in the second masked prompt. Each field accepts up to 19 UTF-16 code units, including spaces. Enter advances or saves and Backspace removes the last character. Esc closes first-run setup.
- At the lock screen, type the password and press Enter. Backspace edits the fixed-capacity buffer. The screen displays one square per UTF-16 code unit (up to 19) and a steady cursor while focused. An incorrect submission clears the buffer, shows an error, and stays locked.
- Tap and release Ctrl alone to toggle Ayuda. Esc also dismisses help. Ctrl combinations, including AltGr input, do not toggle help.
- Esc from the lock screen opens Apagar. Press Esc again to cancel or Enter to close only the preview window. Physical shutdown is pending. No system shutdown command runs. Both panels preserve the typed password and block edits and password submission. Holding Enter or Esc does not repeat the action.
- After unlocking, use Up and Down to move through eight entries in a four-row window. The list wraps at either end. Enter opens the selected placeholder, and Esc returns to the same selection or locks from the launcher. Wi-Fi, Bluetooth and 92% battery on the launcher are simulator demo indicators, not hardware readings.
- Press F2 in the unlocked menu to change the preview password. Enter and confirm the new password. A successful save returns to the lock screen. Esc cancels the change.

Screen transitions invalidate the full client area. On the lock screen, input and focus invalidate the 106 × 15 field, error changes also update the guidance, panels invalidate their fixed bounds, and menu navigation invalidates the old and new rows, or just the list if it scrolls. The clock uses hand-drawn 8 × 10 digits at 2× scale. Windows checks local time once per second and on time changes, focus gain and restore, and updates its region only when the displayed minute or date changes. The renderer draws rows intersecting the paint bounds, and GDI clips the transfer to the update region.

## Credential storage

The preview resolves the Windows LocalAppData known folder and stores `BasaltOS\preview-credential.bin` there. The versioned record contains a 16-byte salt from the Windows system RNG and a 32-byte verifier derived from the exact UTF-16 password bytes with BCrypt PBKDF2-HMAC-SHA256 at 600,000 iterations. Verification compares all 32 bytes and clears the derived value afterward. First-run setup publishes a complete record without overwriting an existing file. An unlocked password change stages a complete record beside the destination before replacing it. An unreadable or malformed record keeps the lock closed. A missing record on startup requires masked setup. There are no password arguments, environment variables, or built-in credentials. [Microsoft BCrypt PBKDF2 documentation](https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptderivekeypbkdf2)

This credential gates the desktop simulator's menu. A user with access to the Windows account can control the preview process and its files. ESP-IDF device binding and firmware authentication are future work. This slice includes no firmware flash, firmware size measurement, or physical hardware testing.

## Automated verification

`core.lock_flow` exercises the portable controller with an injected verifier. `ui.asset_rows` checks the packed palette and high-nibble-first pixel order against unobstructed rendered rows. It also compares scanlines for typing, focus, errors, time, date and panels against the shared invalidation bounds. On Windows, `simulator.preview_flow` runs the credential store, BCrypt, lock controller, and shared renderer together. It checks help toggling, modal input routing, preview close confirmation and cancellation, wrong and correct submissions, masking, menu navigation, unavailable screens, manual locking, replacement, and malformed records. It uses synthetic inputs and a disposable credential file in the test build directory. It does not open the preview window or access the LocalAppData credential.

## Resource measurements and scope

The original asset is 16,232 bytes in read-only data: a 32-byte RGB565 palette plus 16,200 bytes of 4-bit pixels. The reference PNG and decoded BIN match across all 32,400 pixels after conversion to RGB565. The shared renderer requires a single caller-supplied 480-byte RGB565 row. The Windows preview uses that row plus a 960-byte 32-bit GDI conversion row on the stack (1,440 bytes total in pixel buffers); it does not allocate a full framebuffer. It recomputes only rows that intersect the invalidated paint bounds and lets GDI clip the destination. These numbers do not include the CNG library, Windows windowing, or stack overhead and are not measurements of Cardputer heap, timings or power.

Windows verification: Clang 23.1.7, CMake 4.5.1, Ninja 1.13.2; 5/5 CTest checks passed in `build/lock-polish-verify`. Automated checks do not exercise native window messages, focus transitions or live status readings. No ESP-IDF project was built or flashed. Firmware size and actual display latency, free RAM, PBKDF2 time, and power usage remain to be measured with the ESP32-S3 build and Cardputer ADV.
