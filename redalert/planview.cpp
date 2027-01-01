// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

#include "function.h"
#include "planview.h"
#include "planning.h"
#include "beacon.h"
#include <algorithm>
#include <vector>

#ifndef REMASTER_BUILD

/*
** Everything here is only for the local player. The nodes and lines are kept in sorted vectors
** so that shared nodes and lines are drawn only once.
*/
namespace PlanViewTypes
{
    struct ViewNode
    {
        int House;
        TARGET Key;
        CELL Cell;
        COORDINATE Coord;
    };

    struct ViewEdge
    {
        int House;
        TARGET Key1; // The lower key.
        TARGET Key2; // The higher key.
    };

    struct ViewUnitLine
    {
        int House;
        TARGET Key;
        COORDINATE From;
    };

    struct PlanView
    {
        std::vector<ViewNode> Nodes;
        std::vector<ViewEdge> Edges;
        std::vector<ViewUnitLine> UnitLines;
    };

    struct ViewInfo
    {
        COORDINATE View;
        int AbsX;
        int AbsY;
        int Width;
        int Height;
    };
} // namespace PlanViewTypes

using namespace PlanViewTypes;

static bool HasSelection = false;
static int SelectedHouse = -1;
static TARGET SelectedKey = TARGET_NONE;

/*
** Bitmap of the cells that the flags and lines covered at the last draw.
*/
static std::vector<unsigned char> LastCovered(MAP_CELL_TOTAL, 0);
static std::vector<int> LastCells;
static std::vector<unsigned char> NowCovered(MAP_CELL_TOTAL, 0);
static std::vector<int> NowCells;

/*
** The pixels of a coordinate in the view, as Coord_To_Pixel computes them, but also for
** coordinates outside the view. The map pixels are worked out from the raw lepton value, so
** that far cells do not overflow a 16-bit lepton.
*/
static int Abs_Pixel_X(COORDINATE coord)
{
    int const raw = (int)Coord_X(coord);
    return (raw * ICON_PIXEL_W + ICON_LEPTON_W / 2) / ICON_LEPTON_W;
}

static int Abs_Pixel_Y(COORDINATE coord)
{
    int const raw = (int)Coord_Y(coord);
    return (raw * ICON_PIXEL_H + ICON_LEPTON_H / 2) / ICON_LEPTON_H;
}

static void Get_View_Info(ViewInfo& info)
{
    info.View = Map.TacticalCoord;
    info.AbsX = Abs_Pixel_X(info.View);
    info.AbsY = Abs_Pixel_Y(info.View);
    info.Width = Lepton_To_Pixel(Map.TacLeptonWidth);
    info.Height = Lepton_To_Pixel(Map.TacLeptonHeight);
}

static int View_Pixel_X(COORDINATE coord, ViewInfo const& info)
{
    return Abs_Pixel_X(coord) - info.AbsX;
}

static int View_Pixel_Y(COORDINATE coord, ViewInfo const& info)
{
    return Abs_Pixel_Y(coord) - info.AbsY;
}

static bool Cell_In_View(CELL cell, ViewInfo const& info)
{
    int const left = Cell_X(cell) * CELL_PIXEL_W - info.AbsX;
    int const top = Cell_Y(cell) * CELL_PIXEL_H - info.AbsY;
    return left < info.Width && left + CELL_PIXEL_W > 0 && top < info.Height && top + CELL_PIXEL_H > 0;
}

/*
** Clips a line in view pixels to the battlefield. Integer arithmetic, so that far endpoints
** do not lose precision.
*/
static int Out_Code(int x, int y, int left, int top, int right, int bottom)
{
    int code = 0;
    if (x < left) {
        code |= 1;
    } else if (x > right) {
        code |= 2;
    }
    if (y < top) {
        code |= 4;
    } else if (y > bottom) {
        code |= 8;
    }
    return code;
}

static bool Clip_Line(int& x1, int& y1, int& x2, int& y2, int width, int height)
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    int const left = 0;
    int const top = 0;
    int const right = width - 1;
    int const bottom = height - 1;
    int code1 = Out_Code(x1, y1, left, top, right, bottom);
    int code2 = Out_Code(x2, y2, left, top, right, bottom);
    while (true) {
        if (code1 == 0 && code2 == 0) {
            return true;
        }
        if ((code1 & code2) != 0) {
            return false;
        }
        int const code = (code1 != 0) ? code1 : code2;
        long long x = 0;
        long long y = 0;
        if ((code & 8) != 0) {
            if (y2 == y1) {
                return false;
            }
            y = bottom;
            x = x1 + (long long)(x2 - x1) * (bottom - y1) / (y2 - y1);
        } else if ((code & 4) != 0) {
            if (y2 == y1) {
                return false;
            }
            y = top;
            x = x1 + (long long)(x2 - x1) * (top - y1) / (y2 - y1);
        } else if ((code & 2) != 0) {
            if (x2 == x1) {
                return false;
            }
            x = right;
            y = y1 + (long long)(y2 - y1) * (right - x1) / (x2 - x1);
        } else {
            if (x2 == x1) {
                return false;
            }
            x = left;
            y = y1 + (long long)(y2 - y1) * (left - x1) / (x2 - x1);
        }
        if (code == code1) {
            x1 = (int)x;
            y1 = (int)y;
            code1 = Out_Code(x1, y1, left, top, right, bottom);
        } else {
            x2 = (int)x;
            y2 = (int)y;
            code2 = Out_Code(x2, y2, left, top, right, bottom);
        }
    }
}

static bool Node_Less(ViewNode const& a, ViewNode const& b)
{
    if (a.House != b.House) {
        return a.House < b.House;
    }
    return a.Key < b.Key;
}

static bool Node_Same(ViewNode const& a, ViewNode const& b)
{
    return a.House == b.House && a.Key == b.Key;
}

static bool Edge_Less(ViewEdge const& a, ViewEdge const& b)
{
    if (a.House != b.House) {
        return a.House < b.House;
    }
    if (a.Key1 != b.Key1) {
        return a.Key1 < b.Key1;
    }
    return a.Key2 < b.Key2;
}

static bool Edge_Same(ViewEdge const& a, ViewEdge const& b)
{
    return a.House == b.House && a.Key1 == b.Key1 && a.Key2 == b.Key2;
}

static int Find_Node_Index(std::vector<ViewNode> const& nodes, int house, TARGET key)
{
    int low = 0;
    int high = (int)nodes.size() - 1;
    while (low <= high) {
        int const mid = (low + high) / 2;
        ViewNode const& node = nodes[mid];
        if (node.House < house || (node.House == house && node.Key < key)) {
            low = mid + 1;
        } else if (node.House > house || (node.House == house && node.Key > key)) {
            high = mid - 1;
        } else {
            return mid;
        }
    }
    return -1;
}

static bool Is_Own_House(int houseId)
{
    HouseClass* house = Houses.Raw_Ptr(houseId);
    return house != NULL && house == PlayerPtr;
}

/*
** A node is at the center of its cell, or at the center of its object. An object that this
** player cannot see has no node.
*/
static bool Resolve_Node(TARGET key, ViewNode& node)
{
    if (key == TARGET_NONE) {
        return false;
    }
    if (Is_Target_Cell(key)) {
        CELL const cell = As_Cell(key);
        if (cell < 0 || cell >= MAP_CELL_TOTAL || !Map.In_Radar(cell)) {
            return false;
        }
        node.Key = key;
        node.Cell = cell;
        node.Coord = Cell_Coord(cell);
        return true;
    }
    ObjectClass* object = As_Object(key, true);
    if (object == NULL || !object->IsActive || object->Strength <= 0 || object->IsInLimbo) {
        return false;
    }
    if (object->Is_Techno()) {
        TechnoClass* techno = (TechnoClass*)object;
        if (techno->Is_Cloaked(PlayerPtr, true) || !techno->Is_Discovered_By_Player(PlayerPtr)) {
            return false;
        }
    }
    node.Key = key;
    node.Cell = Coord_Cell(object->Center_Coord());
    node.Coord = object->Center_Coord();
    return true;
}

static bool Viewable_Route(PlanRoute const& route, TechnoClass*& unit)
{
    unit = NULL;
    if (PlayerPtr == NULL) {
        return false;
    }
    HouseClass* house = Houses.Raw_Ptr(route.House);
    if (house == NULL || !house->Class.Is_Valid() || !Beacon_Is_Visible(house->Class->House)) {
        return false;
    }
    TechnoClass* tech = As_Techno((TARGET)route.Unit);
    if (tech == NULL || !tech->IsActive || tech->Strength <= 0 || tech->IsInLimbo) {
        return false;
    }
    if ((HouseClass*)tech->House != house) {
        return false;
    }
    RTTIType const rtti = tech->What_Am_I();
    if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_VESSEL) {
        return false;
    }
    unit = tech;
    return true;
}

static void
Add_Edge(std::vector<ViewNode> const& nodes, std::vector<ViewEdge>& edges, int house, TARGET first, TARGET second)
{
    if (first == second) {
        return;
    }
    if (Find_Node_Index(nodes, house, first) < 0 || Find_Node_Index(nodes, house, second) < 0) {
        return;
    }
    ViewEdge edge;
    edge.House = house;
    edge.Key1 = (first < second) ? first : second;
    edge.Key2 = (first < second) ? second : first;
    edges.push_back(edge);
}

static void Build_View(PlanView& view, bool withLines)
{
    view.Nodes.clear();
    view.Edges.clear();
    view.UnitLines.clear();
    if (PlayerPtr == NULL) {
        return;
    }

    std::vector<PlanRoute> const& routes = Plan_Routes();
    for (size_t index = 0; index < routes.size(); index++) {
        PlanRoute const& route = routes[index];
        TechnoClass* unit = NULL;
        if (!Viewable_Route(route, unit)) {
            continue;
        }
        for (int order = 0; order < route.OrderCount; order++) {
            TARGET const key = Plan_Order_Key(route.Orders[order]);
            ViewNode node;
            if (!Resolve_Node(key, node)) {
                continue;
            }
            node.House = route.House;
            view.Nodes.push_back(node);
        }
    }
    std::sort(view.Nodes.begin(), view.Nodes.end(), Node_Less);
    view.Nodes.erase(std::unique(view.Nodes.begin(), view.Nodes.end(), Node_Same), view.Nodes.end());

    if (!withLines) {
        return;
    }

    for (size_t index = 0; index < routes.size(); index++) {
        PlanRoute const& route = routes[index];
        TechnoClass* unit = NULL;
        if (!Viewable_Route(route, unit) || route.OrderCount <= 0) {
            continue;
        }
        TARGET const firstKey = Plan_Order_Key(route.Orders[0]);
        if (Find_Node_Index(view.Nodes, route.House, firstKey) >= 0) {
            ViewUnitLine line;
            line.House = route.House;
            line.Key = firstKey;
            line.From = unit->Center_Coord();
            view.UnitLines.push_back(line);
        }
        for (int order = 0; order + 1 < route.OrderCount; order++) {
            Add_Edge(view.Nodes,
                     view.Edges,
                     route.House,
                     Plan_Order_Key(route.Orders[order]),
                     Plan_Order_Key(route.Orders[order + 1]));
        }
        if (route.LoopStart >= 0 && route.LoopStart < route.OrderCount) {
            Add_Edge(view.Nodes,
                     view.Edges,
                     route.House,
                     Plan_Order_Key(route.Orders[route.OrderCount - 1]),
                     Plan_Order_Key(route.Orders[route.LoopStart]));
        }
    }
    std::sort(view.Edges.begin(), view.Edges.end(), Edge_Less);
    view.Edges.erase(std::unique(view.Edges.begin(), view.Edges.end(), Edge_Same), view.Edges.end());
}

/*
** Puts the foot of the flagpole at the node's pixel. In the 24 by 24 pixels of the shape the
** pole is at the left edge and its foot is 16 pixels from the top, with the shadow below it.
*/
static void Flag_Top_Left(int pixelX, int pixelY, int width, int height, int& left, int& top)
{
    left = pixelX - width / 24;
    top = pixelY - height * 2 / 3;
}

static void Draw_Coord_Line(ViewInfo const& info, COORDINATE first, COORDINATE second, unsigned char color)
{
    int x1 = View_Pixel_X(first, info);
    int y1 = View_Pixel_Y(first, info);
    int x2 = View_Pixel_X(second, info);
    int y2 = View_Pixel_Y(second, info);
    if (!Clip_Line(x1, y1, x2, y2, info.Width, info.Height)) {
        return;
    }
    LogicPage->Draw_Line(Map.TacPixelX + x1, Map.TacPixelY + y1, Map.TacPixelX + x2, Map.TacPixelY + y2, color);
}

static void Draw_Node_Flag(ViewNode const& node, ViewInfo const& info, void const* shapefile, int width, int height)
{
    if (shapefile == NULL || width <= 0 || height <= 0) {
        return;
    }
    HouseClass* house = Houses.Raw_Ptr(node.House);
    if (house == NULL) {
        return;
    }
    int const pixelX = View_Pixel_X(node.Coord, info);
    int const pixelY = View_Pixel_Y(node.Coord, info);
    int left;
    int top;
    Flag_Top_Left(pixelX, pixelY, width, height, left, top);
    if (left + width <= 0 || top + height <= 0 || left >= info.Width || top >= info.Height) {
        return;
    }
    void const* remap = house->Remap_Table(false, REMAP_NORMAL);
    CC_Draw_Shape(shapefile,
                  Frame % 14,
                  left,
                  top,
                  WINDOW_TACTICAL,
                  SHAPE_WIN_REL | SHAPE_FADING | SHAPE_GHOST,
                  remap,
                  Map.UnitShadow,
                  DIR_N);
}

static void Draw_Selection(std::vector<ViewNode> const& nodes, ViewInfo const& info)
{
    if (!HasSelection) {
        return;
    }
    int const index = Find_Node_Index(nodes, SelectedHouse, SelectedKey);
    if (index < 0) {
        return;
    }
    HouseClass* house = Houses.Raw_Ptr(SelectedHouse);
    if (house == NULL) {
        return;
    }
    CELL const cell = nodes[index].Cell;
    int left = Cell_X(cell) * CELL_PIXEL_W - info.AbsX;
    int top = Cell_Y(cell) * CELL_PIXEL_H - info.AbsY;
    int right = left + CELL_PIXEL_W - 1;
    int bottom = top + CELL_PIXEL_H - 1;
    if (right < 0 || bottom < 0 || left >= info.Width || top >= info.Height) {
        return;
    }
    if (left < 0) {
        left = 0;
    }
    if (top < 0) {
        top = 0;
    }
    if (right >= info.Width) {
        right = info.Width - 1;
    }
    if (bottom >= info.Height) {
        bottom = info.Height - 1;
    }
    if (left > right || top > bottom) {
        return;
    }
    unsigned char const color = ColorRemaps[house->RemapColor].Bar;
    LogicPage->Draw_Rect(
        Map.TacPixelX + left, Map.TacPixelY + top, Map.TacPixelX + right, Map.TacPixelY + bottom, color);
}

void Plan_View_Draw(void)
{
    if (PlayerPtr == NULL || (Plan_Route_Count() == 0 && !HasSelection)) {
        return;
    }
    PlanView view;
    Build_View(view, true);
    if (view.Nodes.empty() && view.UnitLines.empty() && view.Edges.empty() && !HasSelection) {
        return;
    }
    ViewInfo info;
    Get_View_Info(info);
    if (info.Width <= 0 || info.Height <= 0) {
        return;
    }

    for (size_t index = 0; index < view.UnitLines.size(); index++) {
        ViewUnitLine const& line = view.UnitLines[index];
        int const nodeIndex = Find_Node_Index(view.Nodes, line.House, line.Key);
        HouseClass* house = Houses.Raw_Ptr(line.House);
        if (nodeIndex < 0 || house == NULL) {
            continue;
        }
        unsigned char const color = ColorRemaps[house->RemapColor].Bar;
        Draw_Coord_Line(info, line.From, view.Nodes[nodeIndex].Coord, color);
    }
    for (size_t index = 0; index < view.Edges.size(); index++) {
        ViewEdge const& edge = view.Edges[index];
        int const first = Find_Node_Index(view.Nodes, edge.House, edge.Key1);
        int const second = Find_Node_Index(view.Nodes, edge.House, edge.Key2);
        HouseClass* house = Houses.Raw_Ptr(edge.House);
        if (first < 0 || second < 0 || house == NULL) {
            continue;
        }
        unsigned char const color = ColorRemaps[house->RemapColor].Bar;
        Draw_Coord_Line(info, view.Nodes[first].Coord, view.Nodes[second].Coord, color);
    }

    void const* shapefile = MFCD::Retrieve("FLAGFLY.SHP");
    int const flagWidth = (shapefile != NULL) ? (int)Get_Build_Frame_Width(shapefile) : 0;
    int const flagHeight = (shapefile != NULL) ? (int)Get_Build_Frame_Height(shapefile) : 0;
    for (size_t index = 0; index < view.Nodes.size(); index++) {
        Draw_Node_Flag(view.Nodes[index], info, shapefile, flagWidth, flagHeight);
    }

    Draw_Selection(view.Nodes, info);
}

static void Clear_Now(void)
{
    for (size_t index = 0; index < NowCells.size(); index++) {
        NowCovered[NowCells[index]] = 0;
    }
    NowCells.clear();
}

static void Mark_Now(int cell)
{
    if (cell < 0 || cell >= MAP_CELL_TOTAL) {
        return;
    }
    if (NowCovered[cell] == 0) {
        NowCovered[cell] = 1;
        NowCells.push_back(cell);
    }
}

static void Mark_Now_XY(int x, int y)
{
    if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H) {
        return;
    }
    Mark_Now(x + y * MAP_CELL_W);
}

static void Mark_Rect(int left, int top, int width, int height, ViewInfo const& info)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    int right = left + width - 1;
    int bottom = top + height - 1;
    if (right < 0 || bottom < 0 || left >= info.Width || top >= info.Height) {
        return;
    }
    if (left < 0) {
        left = 0;
    }
    if (top < 0) {
        top = 0;
    }
    if (right >= info.Width) {
        right = info.Width - 1;
    }
    if (bottom >= info.Height) {
        bottom = info.Height - 1;
    }
    if (left > right || top > bottom) {
        return;
    }
    int const fromX = (left + info.AbsX) / CELL_PIXEL_W;
    int const toX = (right + info.AbsX) / CELL_PIXEL_W;
    int const fromY = (top + info.AbsY) / CELL_PIXEL_H;
    int const toY = (bottom + info.AbsY) / CELL_PIXEL_H;
    for (int y = fromY; y <= toY; y++) {
        for (int x = fromX; x <= toX; x++) {
            Mark_Now_XY(x, y);
        }
    }
}

/*
** Walks the cells that the line passes through, in map pixels, and takes both cells beside a
** diagonal that goes exactly through a corner.
*/
static void Mark_Line_Cells(int x1, int y1, int x2, int y2)
{
    int cellX = x1 / CELL_PIXEL_W;
    int cellY = y1 / CELL_PIXEL_H;
    int const endX = x2 / CELL_PIXEL_W;
    int const endY = y2 / CELL_PIXEL_H;
    int const dx = x2 - x1;
    int const dy = y2 - y1;
    long long const adx = (dx >= 0) ? dx : -(long long)dx;
    long long const ady = (dy >= 0) ? dy : -(long long)dy;
    int const stepX = (dx > 0) ? 1 : ((dx < 0) ? -1 : 0);
    int const stepY = (dy > 0) ? 1 : ((dy < 0) ? -1 : 0);
    long long distX = 0;
    long long distY = 0;
    if (stepX > 0) {
        distX = (long long)(cellX + 1) * CELL_PIXEL_W - x1;
    } else if (stepX < 0) {
        distX = (long long)x1 - (long long)cellX * CELL_PIXEL_W;
    }
    if (stepY > 0) {
        distY = (long long)(cellY + 1) * CELL_PIXEL_H - y1;
    } else if (stepY < 0) {
        distY = (long long)y1 - (long long)cellY * CELL_PIXEL_H;
    }
    Mark_Now_XY(cellX, cellY);
    while (cellX != endX || cellY != endY) {
        if (stepX == 0) {
            cellY += stepY;
            distY += CELL_PIXEL_H;
            Mark_Now_XY(cellX, cellY);
            continue;
        }
        if (stepY == 0) {
            cellX += stepX;
            distX += CELL_PIXEL_W;
            Mark_Now_XY(cellX, cellY);
            continue;
        }
        long long const timeX = distX * ady;
        long long const timeY = distY * adx;
        if (timeX < timeY) {
            cellX += stepX;
            distX += CELL_PIXEL_W;
            Mark_Now_XY(cellX, cellY);
        } else if (timeY < timeX) {
            cellY += stepY;
            distY += CELL_PIXEL_H;
            Mark_Now_XY(cellX, cellY);
        } else {
            Mark_Now_XY(cellX + stepX, cellY);
            Mark_Now_XY(cellX, cellY + stepY);
            cellX += stepX;
            cellY += stepY;
            distX += CELL_PIXEL_W;
            distY += CELL_PIXEL_H;
            Mark_Now_XY(cellX, cellY);
        }
    }
}

static void Mark_Line(int x1, int y1, int x2, int y2, ViewInfo const& info)
{
    if (!Clip_Line(x1, y1, x2, y2, info.Width, info.Height)) {
        return;
    }
    Mark_Line_Cells(x1 + info.AbsX, y1 + info.AbsY, x2 + info.AbsX, y2 + info.AbsY);
}

static void
Compute_Coverage(PlanView const& view, ViewInfo const& info, void const* shapefile, int flagWidth, int flagHeight)
{
    if (shapefile != NULL && flagWidth > 0 && flagHeight > 0) {
        for (size_t index = 0; index < view.Nodes.size(); index++) {
            ViewNode const& node = view.Nodes[index];
            int const pixelX = View_Pixel_X(node.Coord, info);
            int const pixelY = View_Pixel_Y(node.Coord, info);
            int left;
            int top;
            Flag_Top_Left(pixelX, pixelY, flagWidth, flagHeight, left, top);
            Mark_Rect(left, top, flagWidth, flagHeight, info);
        }
    }
    for (size_t index = 0; index < view.UnitLines.size(); index++) {
        ViewUnitLine const& line = view.UnitLines[index];
        int const nodeIndex = Find_Node_Index(view.Nodes, line.House, line.Key);
        if (nodeIndex < 0) {
            continue;
        }
        Mark_Line(View_Pixel_X(line.From, info),
                  View_Pixel_Y(line.From, info),
                  View_Pixel_X(view.Nodes[nodeIndex].Coord, info),
                  View_Pixel_Y(view.Nodes[nodeIndex].Coord, info),
                  info);
    }
    for (size_t index = 0; index < view.Edges.size(); index++) {
        ViewEdge const& edge = view.Edges[index];
        int const first = Find_Node_Index(view.Nodes, edge.House, edge.Key1);
        int const second = Find_Node_Index(view.Nodes, edge.House, edge.Key2);
        if (first < 0 || second < 0) {
            continue;
        }
        Mark_Line(View_Pixel_X(view.Nodes[first].Coord, info),
                  View_Pixel_Y(view.Nodes[first].Coord, info),
                  View_Pixel_X(view.Nodes[second].Coord, info),
                  View_Pixel_Y(view.Nodes[second].Coord, info),
                  info);
    }
    if (HasSelection) {
        int const index = Find_Node_Index(view.Nodes, SelectedHouse, SelectedKey);
        if (index >= 0) {
            CELL const cell = view.Nodes[index].Cell;
            int const left = Cell_X(cell) * CELL_PIXEL_W - info.AbsX;
            int const top = Cell_Y(cell) * CELL_PIXEL_H - info.AbsY;
            Mark_Rect(left, top, CELL_PIXEL_W, CELL_PIXEL_H, info);
        }
    }
}

void Plan_View_Flag_AI(void)
{
    /*
    ** The mode only ends when something asks, and the window can lose focus while Z is held.
    */
    Plan_Is_Active();

    if (Plan_Route_Count() == 0 && LastCells.empty() && !HasSelection) {
        return;
    }

    PlanView view;
    Build_View(view, true);
    if (HasSelection && (!Is_Own_House(SelectedHouse) || Find_Node_Index(view.Nodes, SelectedHouse, SelectedKey) < 0)) {
        Plan_View_Deselect();
    }

    Clear_Now();
    ViewInfo info;
    Get_View_Info(info);
    if (info.Width > 0 && info.Height > 0) {
        void const* shapefile = MFCD::Retrieve("FLAGFLY.SHP");
        int const flagWidth = (shapefile != NULL) ? (int)Get_Build_Frame_Width(shapefile) : 0;
        int const flagHeight = (shapefile != NULL) ? (int)Get_Build_Frame_Height(shapefile) : 0;
        Compute_Coverage(view, info, shapefile, flagWidth, flagHeight);
    }

    static short const one[] = {0, REFRESH_EOL};
    for (size_t index = 0; index < NowCells.size(); index++) {
        CELL const cell = (CELL)NowCells[index];
        if (Map.In_Radar(cell) && Cell_In_View(cell, info)) {
            Map.Refresh_Cells(cell, one);
        }
    }
    for (size_t index = 0; index < LastCells.size(); index++) {
        int const cellIndex = LastCells[index];
        if (NowCovered[cellIndex] != 0) {
            continue;
        }
        CELL const cell = (CELL)cellIndex;
        if (Map.In_Radar(cell) && Cell_In_View(cell, info)) {
            Map.Refresh_Cells(cell, one);
        }
    }

    for (size_t index = 0; index < LastCells.size(); index++) {
        LastCovered[LastCells[index]] = 0;
    }
    LastCells.clear();
    for (size_t index = 0; index < NowCells.size(); index++) {
        int const cell = NowCells[index];
        LastCovered[cell] = 1;
        LastCells.push_back(cell);
    }
    Clear_Now();
}

void Plan_View_Deselect(void)
{
    HasSelection = false;
    SelectedHouse = -1;
    SelectedKey = TARGET_NONE;
}

void Plan_View_Clear(void)
{
    Plan_View_Deselect();
    std::fill(LastCovered.begin(), LastCovered.end(), 0);
    LastCells.clear();
    std::fill(NowCovered.begin(), NowCovered.end(), 0);
    NowCells.clear();
}

/*
** A click in waypoint mode hits the node of the player's own house at the clicked cell, or
** the node whose key is the object under the mouse. The object wins.
*/
static bool Find_Clicked_Node(CELL cell, ObjectClass* object, ViewNode& found)
{
    if (PlayerPtr == NULL) {
        return false;
    }
    PlanView view;
    Build_View(view, false);
    if (object != NULL) {
        TARGET const target = object->As_Target();
        for (size_t index = 0; index < view.Nodes.size(); index++) {
            ViewNode const& node = view.Nodes[index];
            if (Is_Own_House(node.House) && node.Key == target) {
                found = node;
                return true;
            }
        }
    }
    for (size_t index = 0; index < view.Nodes.size(); index++) {
        ViewNode const& node = view.Nodes[index];
        if (Is_Own_House(node.House) && node.Cell == cell) {
            found = node;
            return true;
        }
    }
    return false;
}

bool Plan_View_Handle_Click(CELL cell, ObjectClass* object)
{
    ViewNode node;
    if (!Find_Clicked_Node(cell, object, node)) {
        return false;
    }

    /*
    ** Selected own units connect to the node, instead of moving to it.
    */
    std::vector<TechnoClass*> units;
    for (int index = 0; index < CurrentObject.Count(); index++) {
        ObjectClass* selected = CurrentObject[index];
        if (selected == NULL || !selected->IsActive || selected->IsInLimbo || selected->Strength <= 0) {
            continue;
        }
        RTTIType const rtti = selected->What_Am_I();
        if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_VESSEL) {
            continue;
        }
        TechnoClass* tech = (TechnoClass*)selected;
        if ((HouseClass*)tech->House != PlayerPtr) {
            continue;
        }
        units.push_back(tech);
    }
    if (!units.empty()) {
        for (size_t index = 0; index < units.size(); index++) {
            EventClass event(EventClass::PLAN_CONNECT, TargetClass(units[index]->As_Target()), TargetClass(node.Key));
            OutList.Add(event);
        }
        Plan_Note_Event_Sent();
        bool const old_allow_voice = AllowVoice;
        AllowVoice = true;
        units[0]->Response_Move();
        AllowVoice = old_allow_voice;
        return true;
    }

    HasSelection = true;
    SelectedHouse = node.House;
    SelectedKey = node.Key;
    Beacon_Deselect();
    return true;
}

bool Plan_View_Delete_Key(void)
{
    if (!HasSelection) {
        return false;
    }
    if (PlayerPtr == NULL || !Is_Own_House(SelectedHouse)) {
        Plan_View_Deselect();
        return false;
    }
    PlanView view;
    Build_View(view, false);
    if (Find_Node_Index(view.Nodes, SelectedHouse, SelectedKey) < 0) {
        Plan_View_Deselect();
        return false;
    }
    EventClass event(EventClass::PLAN_DELETE, TargetClass(SelectedKey));
    OutList.Add(event);
    Plan_View_Deselect();
    return true;
}

#endif
