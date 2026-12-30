#pragma once

namespace DialogInput {
    enum class Action { None,
                        Point,
                        Confirm,
                        Cancel,
                        Left,
                        Right,
                        Up,
                        Down };

    // A prompt must be presented before it can act. One controller may
    // change its focus per frame. A second player cannot confirm a row
    // that has not yet been shown, even when both inputs arrive together.
    class Gate {
    public:
        void presented() { ready = true; }

        template<class Keys, class Controller>
        Action take(const Controller &controller) {
            if (!ready) return Action::None;
            const auto &data    = controller.data;
            const auto &last    = controller.lastData;
            const auto edge     = data.buttons_d;
            const bool wireless = !(controller.chan & Keys::CHANNEL_1);
            const bool touch    = !wireless && data.touched;
            if (!edge && (!touch || last.touched)) return Action::None;
            ready = false;
            // Invalid or continued contact cannot click a new dialog. Mixing
            // a press and a touch (or two button edges) has no default action.
            if (touch) return !edge && !last.touched && data.validPointer ? Action::Point : Action::None;
            switch (edge) {
                case Keys::BUTTON_A:
                    if (wireless && data.validPointer) return Action::Point;
                    // Losing IR tracking on A must not hit the highlighted row.
                    return wireless && last.validPointer ? Action::None : Action::Confirm;
                case Keys::BUTTON_B:
                    return Action::Cancel;
                case Keys::BUTTON_LEFT:
                case Keys::STICK_L_LEFT:
                    return Action::Left;
                case Keys::BUTTON_RIGHT:
                case Keys::STICK_L_RIGHT:
                    return Action::Right;
                case Keys::BUTTON_UP:
                case Keys::STICK_L_UP:
                    return Action::Up;
                case Keys::BUTTON_DOWN:
                case Keys::STICK_L_DOWN:
                    return Action::Down;
                default:
                    return Action::None;
            }
        }

    private:
        bool ready = false;
    };
} // namespace DialogInput
