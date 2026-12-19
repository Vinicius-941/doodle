// Platform-neutral digital input contract shared by hosts and games.
#pragma once

#include <array>
#include <cstddef>

enum Button {
    BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT,
    BTN_A, BTN_B, BTN_X, BTN_Y,  // action names remain compatible with existing games
    BTN_L, BTN_R,                // legacy optional shoulder buttons
    BTN_START, BTN_SELECT, BTN_HOME,
    NBUTTONS
};

// Stable logical names for new games; A/B/X/Y remain backward-compatible aliases.
inline constexpr Button BTN_ACTION_1 = BTN_A;
inline constexpr Button BTN_ACTION_2 = BTN_B;
inline constexpr Button BTN_ACTION_3 = BTN_X;
inline constexpr Button BTN_ACTION_4 = BTN_Y;

inline constexpr std::array<const char*, NBUTTONS> buttonNames = {
    "Up", "Down", "Left", "Right", "A", "B", "X", "Y", "L2", "R2", "Start", "Select", "Home"
};

class DigitalInputState {
public:
    void beginFrame() { previous = current; }

    void set(Button button, bool down) { current[static_cast<std::size_t>(button)] = down; }
    bool held(Button button) const { return current[static_cast<std::size_t>(button)]; }
    bool justPressed(Button button) const {
        const auto index = static_cast<std::size_t>(button);
        return current[index] && !previous[index];
    }

private:
    std::array<bool, NBUTTONS> current{};
    std::array<bool, NBUTTONS> previous{};
};
