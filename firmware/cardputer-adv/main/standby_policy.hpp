#pragma once
namespace basalt::device {
// No ESP sleep or GPIO wake assumption. Only slow the existing bounded
// keyboard poll when the display is already dark and all known owners are idle.
struct StandbyConditions {
    bool display_dark, locked, session_ready, input_idle, radios_idle,
         audio_idle, motion_idle, storage_idle;
};
constexpr unsigned standby_delay_ms(const StandbyConditions &state) noexcept {
    return state.display_dark && state.locked && state.session_ready && state.input_idle &&
           state.radios_idle && state.audio_idle && state.motion_idle && state.storage_idle ? 25u : 10u;
}
} // namespace basalt::device