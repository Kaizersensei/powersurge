// Shared helper-atlas presentation. Call begin before NewFrame; controls retain native ImGui IDs. Signed: President.
#pragma once
#include "imgui.h"
namespace ps::ui {
void icons_begin();
void icons_clear();
void icons_refresh();
bool icon_available(const char* key);
float icon_space(const char* key);
bool icon_at(const char* key,ImVec2 position,float maximum=0,ImDrawList* draw=nullptr);
bool icon_inline(const char* key,float maximum=0);
bool icon_button(const char* label,const ImVec2& size=ImVec2(0,0),const char* key=nullptr);
bool icon_selectable(const char* label,bool selected=false,ImGuiSelectableFlags flags=0,const ImVec2& size=ImVec2(0,0),const char* key=nullptr);
void icon_legend(bool* open);
int icons_check(char* error,unsigned capacity);
}
