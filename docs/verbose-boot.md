# Verbose boot

The interactive firmware displays up to six short, progressively revealed lines
after the LCD has initialized, before the existing access screen. The NVS and
keyboard outcomes are those observed by the current boot; the display does not
claim a successful microSD mount (deferred until unlock). No bootloader or
Linux kernel messages are fabricated. No credentials, SD writes, extra radio
operations, or changed authentication paths are involved. A display/keyboard
fault retains the existing bounded peripheral recovery path. Input during the
boot presentation is discarded; retries do not restart the presentation.

The Studio bridge uses the same row renderer with explicitly simulated states,
one step per clock tick, then the existing isolated demo menu. Valid keys during
the trace are discarded, and the frame protocol is unchanged. Physical hardware
and measured boot timing remain pending.
