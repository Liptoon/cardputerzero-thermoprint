#pragma once

#include <string>

#include "platform/keypad.h"

namespace ui {

void start();
void stop();
void onKey(const keypad::Event& event);
void poll();
bool shouldQuit();
int currentScreenId();
bool isTextEditing();
std::string documentText();
void setDocumentText(const std::string& text);
std::string currentImagePath();
void setImagePath(const std::string& path);

}  // namespace ui
