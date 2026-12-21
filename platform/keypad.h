#pragma once

#include <cstdint>
#include <string>

namespace keypad {

enum class Key { Up, Down, Left, Right, Enter, Tab, Esc, Quit, Backspace, Char, Print, Open, Save, Palette };

struct Event {
    Key key = Key::Char;
    uint32_t codepoint = 0;
};

using Handler = void (*)(const Event& event);

bool start(const std::string& device, Handler handler);
void stop();
std::string findDevice();
const char* keyName(Key key);

}  // namespace keypad
