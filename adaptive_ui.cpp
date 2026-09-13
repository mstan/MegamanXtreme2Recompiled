#include "game_extras.h"
#include "gb_custom_view.h"
#include "imgui.h"
extern "C" void game_draw_overlay(struct GBContext *) {
    if (!gb_custom_render || !ImGui::CollapsingHeader("Adaptive widescreen",ImGuiTreeNodeFlags_DefaultOpen)) return;
    const char *labels[]={"Fit window","16:9","21:9","32:9","Native"};
    const int widths[]={-1,256,336,512,160};
    int selected=0;
    for(int i=0;i<5;i++)if(widths[i]==gb_custom_requested_width)selected=i;
    if(ImGui::Combo("View",&selected,labels,5))gb_custom_requested_width=widths[selected];
    bool smooth=gb_custom_interpolation!=0;
    if(ImGui::Checkbox("Interpolation up to 120 Hz (experimental)",&smooth))gb_custom_interpolation=smooth;
    ImGui::TextDisabled("Enemies use the visible range. Camera stays inside each area.");
}
