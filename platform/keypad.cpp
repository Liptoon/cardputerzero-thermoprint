#include "platform/keypad.h"

#include <dirent.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>

#include "lvgl.h"
#include "platform/paths.h"

namespace keypad {

namespace {

constexpr uint32_t kQuitHoldMs = 700;
constexpr uint32_t kPollPeriodMs = 10;

int g_fd = -1;
Handler g_handler = nullptr;
lv_timer_t* g_timer = nullptr;
bool g_esc_down = false;
bool g_esc_quit = false;
uint32_t g_esc_start = 0;
bool g_shift = false;
bool g_ctrl = false;

void emit(Key key, uint32_t cp = 0) {
    if (g_handler != nullptr) {
        g_handler(Event{key, cp});
    }
}

bool has_key(int fd, unsigned int code) {
    unsigned long bits[(KEY_MAX / (8 * sizeof(unsigned long))) + 1] = {0};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0) {
        return false;
    }
    return (bits[code / (8 * sizeof(unsigned long))] >> (code % (8 * sizeof(unsigned long)))) & 1UL;
}

std::string eventName(int fd) {
    char name[256] = {0};
    if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) < 0) {
        return "";
    }
    return name;
}

bool canType(int fd) {
    return has_key(fd, KEY_ENTER) || has_key(fd, KEY_KPENTER) || has_key(fd, KEY_ESC) ||
           has_key(fd, KEY_A);
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

char shiftedDigit(int digit) {
    static const char* symbols = ")!@#$%^&*(";
    return symbols[digit];
}

char letterForCode(int code) {
    switch (code) {
        case KEY_A: return 'a';
        case KEY_B: return 'b';
        case KEY_C: return 'c';
        case KEY_D: return 'd';
        case KEY_E: return 'e';
        case KEY_F: return 'f';
        case KEY_G: return 'g';
        case KEY_H: return 'h';
        case KEY_I: return 'i';
        case KEY_J: return 'j';
        case KEY_K: return 'k';
        case KEY_L: return 'l';
        case KEY_M: return 'm';
        case KEY_N: return 'n';
        case KEY_O: return 'o';
        case KEY_P: return 'p';
        case KEY_Q: return 'q';
        case KEY_R: return 'r';
        case KEY_S: return 's';
        case KEY_T: return 't';
        case KEY_U: return 'u';
        case KEY_V: return 'v';
        case KEY_W: return 'w';
        case KEY_X: return 'x';
        case KEY_Y: return 'y';
        case KEY_Z: return 'z';
        default: return 0;
    }
}

char symbolForCode(int code) {
    switch (code) {
        case KEY_LEFTBRACE: return '!';
        case KEY_RIGHTBRACE: return '@';
        case KEY_SEMICOLON: return '#';
        case KEY_APOSTROPHE: return '$';
        case KEY_GRAVE: return '%';
        case KEY_BACKSLASH: return '^';
        case KEY_COMMA: return '&';
        case KEY_DOT: return '*';
        case KEY_SLASH: return '(';
        case KEY_MUHENKAN: return ')';
        case KEY_KPASTERISK: return '~';
        case KEY_NUMLOCK: return '`';
        case KEY_SCROLLLOCK: return '_';
        case KEY_KP7: return '-';
        case KEY_KP8: return '+';
        case KEY_KP9: return '=';
        case KEY_KPMINUS: return '[';
        case KEY_KP4: return ']';
        case KEY_KP5: return '{';
        case KEY_KP6: return '}';
        case KEY_KP1: return ';';
        case KEY_KP2: return ':';
        case KEY_KP3: return '\'';
        case KEY_KP0: return '"';
        case KEY_KPDOT: return '<';
        case KEY_ZENKAKUHANKAKU: return '>';
        case KEY_102ND: return '\\';
        case KEY_RO: return '|';
        case KEY_KATAKANA: return ',';
        case KEY_HIRAGANA: return '.';
        case KEY_HENKAN: return '/';
        case KEY_KATAKANAHIRAGANA: return '?';
        default: return 0;
    }
}

char charForCode(int code, bool shift) {
    const char letter = letterForCode(code);
    if (letter != 0) {
        return shift ? static_cast<char>(letter - 'a' + 'A') : letter;
    }
    if (code >= KEY_1 && code <= KEY_0) {
        const int digit = code == KEY_0 ? 0 : (code - KEY_1 + 1);
        return shift ? shiftedDigit(digit) : static_cast<char>('0' + digit);
    }
    if (code == KEY_SPACE) {
        return ' ';
    }
    const char symbol = symbolForCode(code);
    if (symbol != 0) {
        return symbol;
    }
    if (code == KEY_MINUS) {
        return shift ? '_' : '-';
    }
    if (code == KEY_EQUAL) {
        return shift ? '+' : '=';
    }
    return 0;
}

void handleEvent(const struct input_event& event) {
    if (event.type != EV_KEY) {
        return;
    }
    const int code = event.code;
    const int value = event.value;

    if (code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT) {
        g_shift = value != 0;
        return;
    }
    if (code == KEY_LEFTCTRL || code == KEY_RIGHTCTRL) {
        g_ctrl = value != 0;
        return;
    }
    if (code == KEY_ESC) {
        if (value == 1) {
            g_esc_down = true;
            g_esc_quit = false;
            g_esc_start = lv_tick_get();
        } else if (value == 0 && g_esc_down) {
            g_esc_down = false;
            if (!g_esc_quit) {
                emit(Key::Esc);
            }
        }
        return;
    }
    if (value != 1) {
        return;
    }

    if (g_ctrl) {
        switch (code) {
            case KEY_P:
                emit(Key::Print);
                return;
            case KEY_O:
                emit(Key::Open);
                return;
            case KEY_S:
                emit(Key::Save);
                return;
            case KEY_SPACE:
                emit(Key::Palette);
                return;
            default:
                break;
        }
    }

    switch (code) {
        case KEY_UP:
            emit(Key::Up);
            return;
        case KEY_DOWN:
            emit(Key::Down);
            return;
        case KEY_LEFT:
            emit(Key::Left);
            return;
        case KEY_RIGHT:
            emit(Key::Right);
            return;
        case KEY_ENTER:
        case KEY_KPENTER:
            emit(Key::Enter);
            return;
        case KEY_TAB:
            emit(g_shift ? Key::Up : Key::Tab);
            return;
        case KEY_BACKSPACE:
            emit(Key::Backspace);
            return;
        case KEY_DELETE:
            emit(Key::Backspace);
            return;
        default:
            break;
    }

    const char ch = charForCode(code, g_shift);
    if (ch != 0) {
        emit(Key::Char, static_cast<uint32_t>(static_cast<unsigned char>(ch)));
    }
}

void closeDevice() {
    if (g_timer != nullptr) {
        lv_timer_delete(g_timer);
        g_timer = nullptr;
    }
    if (g_fd >= 0) {
        ::close(g_fd);
        g_fd = -1;
    }
}

void pollTimer(lv_timer_t*) {
    if (g_fd < 0) {
        return;
    }
    struct input_event event;
    while (true) {
        const ssize_t got = ::read(g_fd, &event, sizeof(event));
        if (got == static_cast<ssize_t>(sizeof(event))) {
            handleEvent(event);
            continue;
        }
        if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            break;
        }
        if (got <= 0) {
            std::fprintf(stderr, "thermoprint: keyboard device closed\n");
            closeDevice();
            return;
        }
    }
    if (g_esc_down && !g_esc_quit && lv_tick_elaps(g_esc_start) >= kQuitHoldMs) {
        g_esc_quit = true;
        emit(Key::Quit);
    }
}

}  // namespace

std::string findDevice() {
    const std::string from_env = platform::env("THERMOPRINT_KEY_DEVICE");
    if (!from_env.empty()) {
        return from_env;
    }
    const char* cardputer = "/dev/input/by-path/platform-3f804000.i2c-event";
    if (access(cardputer, R_OK) == 0) {
        return cardputer;
    }
    std::string best;
    int best_score = 0;
    glob_t matches;
    if (glob("/dev/input/event*", 0, nullptr, &matches) == 0) {
        for (std::size_t i = 0; i < matches.gl_pathc; ++i) {
            const char* path = matches.gl_pathv[i];
            const int fd = open(path, O_RDONLY | O_NONBLOCK);
            if (fd < 0) {
                continue;
            }
            int score = 0;
            if (canType(fd)) {
                score = 1;
                const std::string name = lower(eventName(fd));
                if (name.find("keyboard") != std::string::npos || name.find("tca8418") != std::string::npos ||
                    name.find("keypad") != std::string::npos || name.find("keys") != std::string::npos) {
                    score = 2;
                }
            }
            close(fd);
            if (score > best_score) {
                best_score = score;
                best = path;
            }
        }
        globfree(&matches);
    }
    return best;
}

bool start(const std::string& device, Handler handler) {
    stop();
    g_handler = handler;
    if (device.empty()) {
        return false;
    }
    g_fd = open(device.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (g_fd < 0) {
        return false;
    }
    g_timer = lv_timer_create(pollTimer, kPollPeriodMs, nullptr);
    return true;
}

void stop() {
    closeDevice();
    g_handler = nullptr;
    g_esc_down = false;
    g_esc_quit = false;
    g_shift = false;
    g_ctrl = false;
}

const char* keyName(Key key) {
    switch (key) {
        case Key::Up:
            return "Up";
        case Key::Down:
            return "Down";
        case Key::Left:
            return "Left";
        case Key::Right:
            return "Right";
        case Key::Enter:
            return "Enter";
        case Key::Tab:
            return "Tab";
        case Key::Esc:
            return "Esc";
        case Key::Quit:
            return "Quit";
        case Key::Backspace:
            return "Backspace";
        case Key::Char:
            return "Char";
        case Key::Print:
            return "Ctrl+P";
        case Key::Open:
            return "Ctrl+O";
        case Key::Save:
            return "Ctrl+S";
        case Key::Palette:
            return "Ctrl+Space";
    }
    return "?";
}

}  // namespace keypad
