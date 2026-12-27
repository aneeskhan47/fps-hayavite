// Turns polled key state into single presses (no system calls, unit tested).
#pragma once

class KeyPress
{
public:
    // down: the key is held right now. tapped: it was pressed since the last poll (may already be
    // up again). blocked: presses are meant for something else (rebinding, typing).
    // Returns true once per press: holding the key (auto-repeat) does not trigger it again.
    bool Update(bool down, bool tapped, bool blocked)
    {
        const bool pressed = !m_wasDown && !blocked && (down || tapped);
        m_wasDown = down || blocked;  // a press that starts while blocked must be released first
        return pressed;
    }

private:
    bool m_wasDown = true;  // ignore a press from before the first poll
};
