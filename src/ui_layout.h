// SPDX-License-Identifier: CPAL-1.0
// The contents of this file are subject to the Common Public Attribution License Version 1.0
// (the "License"); you may not use this file except in compliance with the License. You may
// obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
// The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
// been added to cover use of software over a computer network and provide for limited
// attribution for the Original Developer. In addition, Exhibit A has been modified to be
// consistent with Exhibit B.
// Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
// ANY KIND, either express or implied. See the License for the specific language governing
// rights and limitations under the License.
// The Original Code is ICC Navigator and RouteForge, including their original build scripts and
// tests.
// The Initial Developer and Original Developer is HighCard9.
// All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

// Shared Win32 control IDs and tabbed layout geometry. app.cpp places real
// HWNDs from these rects; the Linux layout test checks the same numbers.
namespace ui {
constexpr int REFRESH = 101, ATTACH = 102, DETACH = 103, PROCESSES = 104,
              ROSTER = 105;
constexpr int LIVE_START = 120, LIVE_END = 121, PLAN = 122, SAMPLE = 123,
              EXPORT = 124, ZOOM_IN = 125, ZOOM_OUT = 126, MAP_SELECT = 127,
              MOVE = 128, STOP = 129, STOP_HOTKEY = 130, MOVE_MODE = 131,
              CENTER_LIVE = 132, SHOW_NPCS = 133, TRAIL_HISTORY = 134,
              DPS = 135, OVERLAY = 136, OVERLAY_RANGE = 137, GATHER = 138,
              GATHER_STOP = 139, LOOP_DRAW = 140, LOOP_CLEAR = 141,
              LOOP_SAVE = 142, LOOP_LOAD = 143, HILLSBRAD = 144,
              PROFESSION = 145, INTERACT_KEY = 146, WORLDMAP_MODE = 147,
              SHOW_NAVMESH = 148, SMOOTH_FLIGHT = 149, ADVANCED = 150,
              INGAME_PATH = 151, TOGGLE_HERBS = 152, TOGGLE_MINING = 153,
              TOGGLE_CHESTS = 154, TOGGLE_SKIN = 155, ACTIVITY = 156,
              MOUNT_KEY = 157, SHOLAZAR = 158, LEVEL_FLIGHT_Z = 159,
              SAVE_LEVELED = 160, DLL_HARVEST = 161, REVIVE = 162;
constexpr int STATUS = 200, ROUTE = 201, MESH = 202, CANVAS = 203,
              MOVEMENT = 204, OVERLAY_STATUS = 205;
constexpr int SEC_CLIENT = 210, SEC_ROUTE = 211, SEC_GATHER = 212,
              SEC_OVERLAY = 213, SEC_DIAG = 214, SEC_CONTROLS = 215;
constexpr int LABEL_INTERACT = 216, LABEL_MOUNT = 217;
constexpr int TAB_GATHER = 220, TAB_ROUTE = 221, TAB_MAP = 222, TAB_DIAG = 223;

enum Tab { TabGather = 0, TabRoute = 1, TabMap = 2, TabDiag = 3, TabCount = 4 };

constexpr int kDefaultW = 1360, kDefaultH = 900;
constexpr int kMinW = 1280, kMinH = 720;
constexpr int kSidebarW = 400;
constexpr int kPad = 16;
constexpr int kGap = 8;
constexpr int kTitleH = 56;
constexpr int kStatusBarH = 46;
constexpr int kComboDropH = 180;

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
  int right() const { return x + w; }
  int bottom() const { return y + h; }
};

struct Item {
  int id = 0;
  Rect rect;
  int dropH = 0;
  bool visible = false;
  bool sidebar = true;
  const char *name = "";
  const char *label = "";
  int minW = 24;
  int minH = 16;
};

struct Layout {
  int windowW = 0, windowH = 0;
  int tab = TabGather;
  int contentBottom = 0;
  Rect sidebar, canvas, statusBar, viewport;
  std::vector<Item> items;
  std::vector<Rect> cards;
};

inline int scalePx(int value, double scale) {
  return static_cast<int>(value * scale + 0.5);
}

inline Rect scaledRect(const Rect &r, double scale) {
  Rect out;
  out.x = scalePx(r.x, scale);
  out.y = scalePx(r.y, scale);
  out.w = scalePx(r.w, scale);
  out.h = scalePx(r.h, scale);
  return out;
}

inline bool overlaps(const Rect &a, const Rect &b) {
  return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0 && a.x < b.right() &&
         b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

inline bool contains(const Rect &outer, const Rect &inner) {
  return inner.x >= outer.x && inner.y >= outer.y &&
         inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}

inline int labelMinWidth(const char *label) {
  if (!label || !*label)
    return 24;
  return static_cast<int>(std::strlen(label)) * 7 + 18;
}

struct Builder {
  Layout layout;
  int y = 0;
  int innerW = 0;
  int colW = 0;
  int tab = TabGather;

  void add(int id, int x, int yy, int w, int h, bool visible, const char *name,
           const char *label, int minH, int dropH = 0, bool sidebar = true) {
    Item item;
    item.id = id;
    item.rect = {x, yy, w, h};
    item.dropH = dropH;
    item.visible = visible;
    item.sidebar = sidebar;
    item.name = name;
    item.label = label;
    item.minW = std::min(w, std::max(24, labelMinWidth(label)));
    item.minH = minH;
    layout.items.push_back(item);
  }

  int top = 0, inset = 12;
  static constexpr int left = kPad * 2;
  void begin(int id, const char *label) {
    top = y;
    y += inset;
    full(id, 20, label, label);
  }
  void end() {
    y += inset - kGap;
    layout.cards.push_back({kPad, top, kSidebarW - 2*kPad, y-top});
    y += 12;
  }
  void full(int id, int height, const char *name, const char *label = "", int drop = 0) {
    add(id, left, y, innerW, height, true, name, label, height, drop);
    y += height + kGap;
  }
  void pair(int a, int b, int height, const char *first, const char *second) {
    add(a, left, y, colW, height, true, first, first, height);
    add(b, left+colW+kGap, y, colW, height, true, second, second, height);
    y += height + kGap;
  }
};

inline Layout computeLayout(int windowW, int windowH, int tab, bool = true) {
  if (tab < 0 || tab >= TabCount)
    tab = TabGather;
  Builder b;
  b.layout.windowW = windowW;
  b.layout.windowH = windowH;
  b.layout.tab = tab;
  b.innerW = kSidebarW - 4*kPad;
  b.colW = (b.innerW - kGap)/2;
  const bool compact = windowH < 845;
  const int button = compact ? 28 : 34;
  const int check = compact ? 20 : 26;
  const int combo = compact ? 28 : 34;
  b.inset = compact ? 8 : 12;
  b.y = compact ? 44 : kTitleH;
  b.begin(SEC_CLIENT, "Process Attachment");
  b.full(PROCESSES, combo, "processes", "", kComboDropH);
  b.pair(REFRESH, ATTACH, button, "Refresh", "Attach");
  b.full(STATUS, 36, "attach-status");
  b.end();
  b.begin(SEC_CONTROLS, "Controls");
  b.pair(GATHER, STOP, button+4, "Start gathering", "Stop   F8");
  b.full(MOVEMENT, compact ? 36 : 48, "movement-status");
  b.full(DLL_HARVEST, check, "DLL harvesting", "DLL harvesting");
  b.end();

  const int tabW = (kSidebarW-2*kPad-8)/4;
  const char *labels[] = {"Gather","Route","Map","Log"};
  b.layout.cards.push_back({kPad,b.y,kSidebarW-2*kPad,button+10});
  for (int i=0; i<4; ++i)
    b.add(TAB_GATHER+i,kPad+5+i*tabW,b.y+5,tabW-2,button,true,labels[i],labels[i],26);
  b.y += button+10+12;
  const int bodyTop = b.y;
  switch (tab) {
  case TabGather:
    b.begin(SEC_GATHER, "Gathering Settings");
    b.pair(TOGGLE_HERBS, TOGGLE_MINING, check, "Herbs", "Mining");
    b.pair(TOGGLE_CHESTS, TOGGLE_SKIN, check, "Chests", "Skinning");
    b.pair(SMOOTH_FLIGHT, REVIVE, check, "Smooth flight", "Corpse run");
    b.y += compact ? 4 : 14;
    for (int i=0; i<2; ++i) {
      const int x = Builder::left + i*(b.colW+kGap);
      const char *name = i ? "Mount" : "Interact";
      b.add(i ? LABEL_MOUNT : LABEL_INTERACT,x,b.y,80,32,true,name,name,20);
      b.add(i ? MOUNT_KEY : INTERACT_KEY,x+90,b.y,62,32,true,"key","",24);
    }
    b.y += 32+kGap+4;
    break;
  case TabRoute:
    b.begin(SEC_ROUTE, "Route Settings");
    b.full(MAP_SELECT, combo, "map", "", kComboDropH);
    b.pair(LOOP_LOAD, LOOP_DRAW, button, "Load loop", "Draw loop");
    b.pair(LOOP_SAVE, LOOP_CLEAR, button, "Save loop", "Clear loop");
    b.pair(LEVEL_FLIGHT_Z, SAVE_LEVELED, button, "Level flight Z", "Save leveled XML");
    b.full(ROUTE, compact ? 36 : 54, "route-status");
    break;
  case TabMap:
    b.begin(SEC_OVERLAY, "Map Settings");
    b.pair(OVERLAY, INGAME_PATH, check, "In-game overlay", "In-game path");
    b.pair(SHOW_NPCS, SHOW_NAVMESH, check, "Nearby NPC IDs", "Navmesh");
    b.full(OVERLAY_RANGE, combo, "overlay-range", "", kComboDropH);
    b.full(WORLDMAP_MODE, combo, "worldmap", "", kComboDropH);
    b.full(TRAIL_HISTORY, combo, "trail", "", kComboDropH);
    b.full(CENTER_LIVE, button, "center", "Center on player");
    break;
  case TabDiag:
    b.begin(SEC_DIAG, "Clients and Activity");
    b.full(ROSTER, compact ? 44 : 60, "roster");
    b.pair(DETACH, EXPORT, button, "Detach selected", "Export diagnostics");
    b.full(ACTIVITY, std::max(76,windowH-kStatusBarH-b.y-30), "activity");
    break;
  }
  b.end();
  b.layout.contentBottom = b.y;
  const int viewBottom = std::max(bodyTop + 80, windowH - kStatusBarH);
  b.layout.viewport = {0, bodyTop, kSidebarW, viewBottom - bodyTop};
  b.layout.sidebar = {0, 0, kSidebarW, windowH - kStatusBarH};
  b.layout.statusBar = {0, windowH - kStatusBarH, windowW, kStatusBarH};
  b.layout.canvas = {kSidebarW + 8, 8, std::max(160, windowW - kSidebarW - 16),
                     std::max(160, windowH - kStatusBarH - 16)};

  Item canvas;
  canvas.id = CANVAS;
  canvas.rect = b.layout.canvas;
  canvas.visible = true;
  canvas.sidebar = false;
  canvas.name = "canvas";
  canvas.minW = 160;
  canvas.minH = 160;
  b.layout.items.push_back(canvas);

  const int statusY = windowH-kStatusBarH+4;
  b.add(MESH,16,statusY,windowW*2/3-32,38,true,"mesh","",32,0,false);
  b.add(OVERLAY_STATUS,windowW*2/3,statusY,windowW/3-16,38,true,"overlay-status","",32,0,false);
  return b.layout;
}

inline const Item *findItem(const Layout &layout, int id) {
  for (const auto &item : layout.items)
    if (item.id == id)
      return &item;
  return nullptr;
}
} // namespace ui
