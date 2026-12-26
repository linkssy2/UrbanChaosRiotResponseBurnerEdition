#pragma once

// Stable key codes used by the shared keyboard profiles and menu prompts.
enum : unsigned {
    VK_LBUTTON = 1, VK_RBUTTON = 2, VK_MBUTTON = 4, VK_XBUTTON1, VK_XBUTTON2,
    VK_BACK = 8, VK_TAB, VK_RETURN = 13, VK_SHIFT = 16, VK_CONTROL, VK_MENU,
    VK_ESCAPE = 27, VK_SPACE = 32, VK_PRIOR, VK_NEXT, VK_END, VK_HOME,
    VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN, VK_INSERT = 45, VK_DELETE,
    VK_LWIN = 91, VK_RWIN, VK_F1 = 112, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6,
    VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12, VK_LSHIFT = 160, VK_RSHIFT,
    VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU
};
int TrialKeyMask(unsigned key);
