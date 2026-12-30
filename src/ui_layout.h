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
              TOGGLE_CHESTS = 154, TOGGLE_SKIN = 155, AVOID_MOBS = 156,
              MOUNT_KEY = 157, SHOLAZAR = 158, LEVEL_FLIGHT_Z = 159,
              SAVE_LEVELED = 160, DLL_HARVEST = 161, REVIVE = 162;
constexpr int STATUS = 200, ROUTE = 201, MESH = 202, CANVAS = 203,
              MOVEMENT = 204, OVERLAY_STATUS = 205;
constexpr int SEC_CLIENT = 210, SEC_ROUTE = 211, SEC_GATHER = 212,
              SEC_OVERLAY = 213, SEC_DIAG = 214, SEC_ADVANCED = 215;
constexpr int LABEL_INTERACT = 216, LABEL_MOUNT = 217;
constexpr int TAB_GATHER = 220, TAB_ROUTE = 221, TAB_MAP = 222, TAB_DIAG = 223;

enum Tab { TabGather = 0, TabRoute = 1, TabMap = 2, TabDiag = 3, TabCount = 4 };

constexpr int kDefaultW = 1360, kDefaultH = 900;
constexpr int kMinW = 1280, kMinH = 720;
constexpr int kSidebarW = 400;
constexpr int kPad = 16;
constexpr int kGap = 8;
constexpr int kTitleH = 36;
constexpr int kStatusBarH = 32;
constexpr int kBtnH = 28;
constexpr int kCheckH = 22;
constexpr int kComboH = 26;
constexpr int kHeaderH = 20;
constexpr int kEditH = 24;
constexpr int kTabH = 28;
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

  void header(int id, const char *label, bool visible) {
    add(id, kPad, y, innerW, kHeaderH, visible, label, label, 18);
    if (visible)
      y += kHeaderH + 6;
  }

  void full(int id, int h, const char *name, const char *label, int minH,
            bool visible, int dropH = 0) {
    add(id, kPad, visible ? y : 0, innerW, visible ? h : 1, visible, name, label,
        visible ? minH : 1, dropH);
    if (visible)
      y += h + kGap;
  }

  void pair(int idA, int idB, int h, const char *nameA, const char *labelA,
            const char *nameB, const char *labelB, int minH, bool visible) {
    add(idA, kPad, visible ? y : 0, colW, visible ? h : 1, visible, nameA,
        labelA, visible ? minH : 1);
    add(idB, kPad + colW + kGap, visible ? y : 0, colW, visible ? h : 1, visible,
        nameB, labelB, visible ? minH : 1);
    if (visible)
      y += h + kGap;
  }
};

inline Layout computeLayout(int windowW, int windowH, int tab,
                            bool advancedOpen = true) {
  (void)advancedOpen;
  if (tab < 0 || tab >= TabCount)
    tab = TabGather;
  Builder b;
  b.layout.windowW = windowW;
  b.layout.windowH = windowH;
  b.layout.tab = tab;
  b.tab = tab;
  b.innerW = kSidebarW - kPad * 2;
  b.colW = (b.innerW - kGap) / 2;
  b.y = kTitleH;

  b.header(SEC_CLIENT, "Client / Attach", true);
  b.full(PROCESSES, kComboH, "processes", "", 24, true, kComboDropH);
  b.pair(REFRESH, ATTACH, kBtnH, "refresh", "Refresh", "attach", "Attach", 26,
         true);
  b.full(STATUS, 26, "attach-status", "", 24, true);
  b.pair(GATHER, STOP, 32, "gather", "Start gathering", "stop", "Stop / F8", 28,
         true);
  b.full(MOVEMENT, 40, "movement-status", "", 40, true);
  b.full(DLL_HARVEST, kCheckH, "dll-harvest", "DLL harvesting", 20, true);

  const int tabW = (b.innerW - kGap * 3) / 4;
  const int tabIds[] = {TAB_GATHER, TAB_ROUTE, TAB_MAP, TAB_DIAG};
  const char *tabNames[] = {"tab-gather", "tab-route", "tab-map", "tab-diag"};
  const char *tabLabels[] = {"Gather", "Route", "Map", "Log"};
  for (int i = 0; i < 4; ++i)
    b.add(tabIds[i], kPad + i * (tabW + kGap), b.y, tabW, kTabH, true,
          tabNames[i], tabLabels[i], 24);
  b.y += kTabH + 10;
  const int bodyTop = b.y;

  const bool gather = tab == TabGather;
  b.header(SEC_GATHER, "Gathering & Profession", gather);
  b.pair(TOGGLE_HERBS, TOGGLE_MINING, kCheckH, "herbs", "Herbs", "mining",
         "Mining", 20, gather);
  b.pair(TOGGLE_CHESTS, TOGGLE_SKIN, kCheckH, "chests", "Chests", "skinning",
         "Skinning", 20, gather);
  b.full(SMOOTH_FLIGHT, kCheckH, "smooth-flight", "Smooth flight (WoW / DLL)",
         20, gather);
  b.pair(AVOID_MOBS, REVIVE, kCheckH, "avoid-mobs", "Avoid mobs",
         "revive", "Corpse run", 20, gather);
  b.add(LABEL_INTERACT, kPad, gather ? b.y : 0, 72, gather ? kEditH : 1, gather,
        "interact-label", "Interact", gather ? 18 : 1);
  b.add(INTERACT_KEY, kPad + 76, gather ? b.y : 0, 72, gather ? kEditH : 1,
        gather, "interact-key", "", gather ? 22 : 1);
  b.add(LABEL_MOUNT, kPad + 160, gather ? b.y : 0, 64, gather ? kEditH : 1,
        gather, "mount-label", "Mount", gather ? 18 : 1);
  b.add(MOUNT_KEY, kPad + 228, gather ? b.y : 0, 72, gather ? kEditH : 1, gather,
        "mount-key", "", gather ? 22 : 1);
  if (gather)
    b.y += kEditH + kGap;


  const bool route = tab == TabRoute;
  b.header(SEC_ROUTE, "Route & Flight", route);
  b.full(MAP_SELECT, kComboH, "map", "", 24, route, kComboDropH);
  b.pair(LOOP_DRAW, LOOP_LOAD, kBtnH, "draw-loop", "Draw loop", "load-loop",
         "Load loop", 26, route);
  b.pair(LOOP_SAVE, LOOP_CLEAR, kBtnH, "save-loop", "Save loop", "clear-loop",
         "Clear loop", 26, route);
  b.pair(HILLSBRAD, SHOLAZAR, kBtnH, "hillsbrad", "Hillsbrad loop", "sholazar",
         "Sholazar fly", 26, route);
  b.pair(LEVEL_FLIGHT_Z, SAVE_LEVELED, kBtnH, "level-z", "Level flight Z",
         "save-leveled", "Save leveled XML", 22, route);
  b.full(ROUTE, 56, "route-status", "", 36, route);

  const bool map = tab == TabMap;
  b.header(SEC_OVERLAY, "Overlay & Map", map);
  b.full(OVERLAY, kCheckH, "overlay", "In-game overlay (selected client)", 20,
         map);
  b.full(INGAME_PATH, kCheckH, "ingame-path", "In-game path (DLL)", 20, map);
  b.full(OVERLAY_RANGE, kComboH, "overlay-range", "", 24, map, kComboDropH);
  b.full(SHOW_NPCS, kCheckH, "show-npcs", "Show nearby NPC IDs", 20, map);
  b.full(SHOW_NAVMESH, kCheckH, "show-navmesh", "Show Navmesh Wireframe", 20,
         map);
  b.full(WORLDMAP_MODE, kComboH, "worldmap", "", 24, map, kComboDropH);
  b.full(TRAIL_HISTORY, kComboH, "trail", "", 24, map, kComboDropH);
  b.add(CENTER_LIVE, kPad, map ? b.y : 0, b.colW, map ? kBtnH : 1, map, "center",
        "Centre on player", map ? 26 : 1);
  b.add(ZOOM_IN, kPad + b.colW + kGap, map ? b.y : 0, (b.colW - kGap) / 2,
        map ? kBtnH : 1, map, "zoom-in", "Zoom in", map ? 26 : 1);
  b.add(ZOOM_OUT, kPad + b.colW + kGap + (b.colW - kGap) / 2 + kGap,
        map ? b.y : 0, (b.colW - kGap) / 2, map ? kBtnH : 1, map, "zoom-out",
        "Zoom out", map ? 26 : 1);
  if (map)
    b.y += kBtnH + kGap;

  const bool diag = tab == TabDiag;
  b.header(SEC_DIAG, "Diagnostics / Log", diag);
  b.pair(EXPORT, ADVANCED, 30, "export", "Export diagnostics", "advanced",
         "Advanced", 26, diag);
  b.header(SEC_ADVANCED, "Advanced", diag);
  b.full(DETACH, kBtnH, "detach", "Detach selected", 26, diag);
  b.full(ROSTER, 56, "roster", "", 48, diag);
  const int editW = (b.innerW - kGap * 2) / 3;
  for (int i = 0; i < 6; ++i) {
    const int col = i % 3;
    const int row = i / 3;
    b.add(300 + i, kPad + col * (editW + kGap),
          diag ? b.y + row * (kEditH + kGap) : 0, editW, diag ? kEditH : 1, diag,
          "coord", "", diag ? 22 : 1);
  }
  if (diag)
    b.y += 2 * (kEditH + kGap);
  b.pair(LIVE_START, LIVE_END, kBtnH, "live-start", "Use selected position",
         "live-end", "Use selected position", 26, diag);
  b.pair(PLAN, SAMPLE, kBtnH, "plan", "Calculate route", "sample",
         "Sample route", 26, diag);
  b.pair(MOVE, DPS, kBtnH, "move", "Start move (5s)", "dps",
         "Marrowgar DPS", 26, diag);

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

  const int statusY = windowH - kStatusBarH + 6;
  b.add(MESH, 12, statusY, std::max(200, windowW / 2 - 16), 20, true, "mesh", "",
        16, 0, false);
  b.add(OVERLAY_STATUS, windowW / 2, statusY, std::max(160, windowW / 2 - 12), 20,
        true, "overlay-status", "", 16, 0, false);
  return b.layout;
}

inline const Item *findItem(const Layout &layout, int id) {
  for (const auto &item : layout.items)
    if (item.id == id)
      return &item;
  return nullptr;
}
} // namespace ui
