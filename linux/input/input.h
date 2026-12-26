#pragma once

namespace input { struct Pad; }

void TrialInputWindow(void* window);
void TrialInputUi();
void TrialInputMouse(float x, float y, bool right, bool middle);
void TrialInputPad(int port, input::Pad& pad);
