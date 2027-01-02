#include "icons.hpp"

namespace GE_Editor::Icons
{

namespace
{

struct Canvas
{
    ImVec2 center;
    float size{};
    ImU32 color{};
    float stroke{};
    ImDrawList* draw = ImGui::GetWindowDrawList();

    ImVec2 p(float x, float y) const { return {center.x+(x-12)*size/24, center.y+(y-12)*size/24}; }
    void line(float x, float y, float a, float b) const { draw->AddLine(p(x,y), p(a,b), color, stroke); }
};

}

void axes(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.line(7,17,7,5); c.line(7,17,19,17); c.line(7,17,16,8);
    c.draw->AddTriangleFilled(c.p(7,2), c.p(4.5f,6), c.p(9.5f,6), color);
    c.draw->AddTriangleFilled(c.p(22,17), c.p(18,14.5f), c.p(18,19.5f), color);
    c.draw->AddTriangleFilled(c.p(18,6), c.p(13.5f,7), c.p(17,10.5f), color);
}

void camera(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.draw->AddRect(c.p(2,6), c.p(15,18), color, size/24, 0, stroke);
    c.draw->PathLineTo(c.p(15,10)); c.draw->PathLineTo(c.p(22,6));
    c.draw->PathLineTo(c.p(22,18)); c.draw->PathLineTo(c.p(15,14));
    c.draw->PathStroke(color, ImDrawFlags_Closed, stroke);
}

void light(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.draw->PathLineTo(c.p(9,17));
    c.draw->PathBezierCubicCurveTo(c.p(9,14), c.p(5,14), c.p(5,9));
    c.draw->PathBezierCubicCurveTo(c.p(5,5), c.p(8,2), c.p(12,2));
    c.draw->PathBezierCubicCurveTo(c.p(16,2), c.p(19,5), c.p(19,9));
    c.draw->PathBezierCubicCurveTo(c.p(19,14), c.p(15,14), c.p(15,17));
    c.draw->PathStroke(color, ImDrawFlags_Closed, stroke);
    c.line(10,20,14,20);
}

void script(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.draw->PathLineTo(c.p(7,7)); c.draw->PathLineTo(c.p(3,12)); c.draw->PathLineTo(c.p(7,17));
    c.draw->PathStroke(color, 0, stroke);
    c.draw->PathLineTo(c.p(17,7)); c.draw->PathLineTo(c.p(21,12)); c.draw->PathLineTo(c.p(17,17));
    c.draw->PathStroke(color, 0, stroke);
    c.line(14,4,10,20);
}

void mesh(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.draw->PathLineTo(c.p(12,2)); c.draw->PathLineTo(c.p(21,7)); c.draw->PathLineTo(c.p(21,17));
    c.draw->PathLineTo(c.p(12,22)); c.draw->PathLineTo(c.p(3,17)); c.draw->PathLineTo(c.p(3,7));
    c.draw->PathStroke(color, ImDrawFlags_Closed, stroke);
    c.line(3,7,12,12); c.line(21,7,12,12); c.line(12,12,12,22);
}

void scene(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.draw->AddRect(c.p(9,3), c.p(15,8), color, 0, 0, stroke);
    c.draw->AddRect(c.p(2,16), c.p(8,21), color, 0, 0, stroke);
    c.draw->AddRect(c.p(16,16), c.p(22,21), color, 0, 0, stroke);
    c.line(12,8,12,12); c.line(5,12,19,12);
    c.line(5,12,5,16); c.line(19,12,19,16);
}

void material(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.draw->AddCircle(c.p(12,12), 9*size/24, color, 24, stroke);
    c.draw->AddBezierCubic(c.p(6,12), c.p(6,8), c.p(8,6), c.p(12,6), color, stroke);
    c.draw->AddBezierCubic(c.p(5,17), c.p(9,19), c.p(17,16), c.p(21,11), color, stroke);
}

void texture(ImVec2 center, float size, ImU32 color, float stroke)
{
    const Canvas c{.center=center, .size=size, .color=color, .stroke=stroke};
    c.draw->AddRect(c.p(2,4), c.p(22,20), color, size/24, 0, stroke);
    c.draw->AddCircle(c.p(16,9), 2*size/24, color, 12, stroke);
    c.line(2,18,8,12); c.line(8,12,13,17);
    c.line(13,17,17,14); c.line(17,14,22,19);
}

void more(ImVec2 center, float spacing, float radius, ImU32 color)
{
    for (int dot=-1; dot<=1; ++dot)
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(center.x, center.y+float(dot)*spacing), radius, color);
}
} // namespace GE_Editor::Icons
