# Basalt OS roadmap

## Current engineering status

The desktop project uses a native Windows preview and the local BSF1 bridge.
The [REF review](docs/architecture/refactoring-results.md) records the shared
core and renderer changes, host results and remaining checks. Next steps are
independent review, Windows and Linux CI, all three ESP-IDF builds and the
ADV bench checklist.

## Original milestones

The status column reflects the original plan. See the [current scope](README.md)
for implemented capabilities.

The original phase plan below tracks desktop milestones separately from the
[Cardputer ADV inventory and bench checklist](docs/cardputer-adv.md). HW-007
has offline interface simulation only. HW-008 adds opt-in voltage reporting.
HW-009–011 cover build checks, recovery and physical validation. Board results
remain pending.

| Phase | Branch | Goal | Status |
| --- | --- | --- | --- |
| 01 · Project foundation | `feature/project-foundation` | Architecture and build foundation | In progress |
| 02 · Desktop simulator | `feature/desktop-simulator` | SDL2 simulator | Pending |
| 03 · Hardware abstraction | `feature/hardware-abstraction` | Platform abstraction | Pending |
| 04 · Graphics engine | `feature/graphics-engine` | Optimized graphics engine | Pending |
| 05 · UI components | `feature/ui-components` | Reusable UI components | Pending |
| 06 · Boot system | `feature/boot-system` | Boot sequence | Pending |
| 07 · Authentication | `feature/authentication` | Local password and lock screen | Pending |
| 08 · Desktop shell | `feature/desktop-shell` | Main desktop | Pending |
| 09 · Application manager | `feature/application-manager` | Application lifecycle | Pending |
| 10 · Settings | `feature/settings` | Persistent settings | Pending |
| 11 · Storage service | `feature/storage-service` | Storage service | Pending |
| 12 · Cardputer integration | `feature/cardputer-integration` | Physical device integration | In progress |
| 13 · Network service | `feature/network-service` | Connectivity | Pending |
| 14 · Power management | `feature/power-management` | Power optimization | Pending |
| 15 · Firmware updates | `feature/firmware-updates` | OTA updates | Pending |
