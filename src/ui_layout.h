#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

// Shared Win32 control IDs and layout geometry. app.cpp places real HWNDs from
// these rects; the Linux layout test checks the same numbers.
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
              SAVE_LEVELED = 160, DLL_HARVEST = 161;
constexpr int STATUS = 200, ROUTE = 201, MESH = 202, CANVAS = 203,
              MOVEMENT = 204, OVERLAY_STATUS = 205;
constexpr int SEC_CLIENT = 210, SEC_ROUTE = 211, SEC_GATHER = 212,
              SEC_OVERLAY = 213, SEC_DIAG = 214, SEC_ADVANCED = 215;
constexpr int LABEL_INTERACT = 216, LABEL_MOUNT = 217;

constexpr int kDefaultW = 1360, kDefaultH = 900;
constexpr int kMinW = 1100, kMinH = 700;
constexpr int kSidebarW = 400;
constexpr int kPad = 16;
constexpr int kGap = 8;
constexpr int kTitleH = 48;
constexpr int kStatusBarH = 32;
constexpr int kBtnH = 28;
constexpr int kCheckH = 22;
constexpr int kComboH = 26;
constexpr int kHeaderH = 20;
constexpr int kEditH = 24;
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
  int scrollY = 0, maxScroll = 0, contentH = 0;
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

  void header(int id, const char *label) {
    add(id, kPad, y, innerW, kHeaderH, true, label, label, 18);
    y += kHeaderH + 6;
  }

  void full(int id, int h, const char *name, const char *label, int minH,
            int dropH = 0) {
    add(id, kPad, y, innerW, h, true, name, label, minH, dropH);
    y += h + kGap;
  }

  void pair(int idA, int idB, int h, const char *nameA, const char *labelA,
            const char *nameB, const char *labelB, int minH) {
    add(idA, kPad, y, colW, h, true, nameA, labelA, minH);
    add(idB, kPad + colW + kGap, y, colW, h, true, nameB, labelB, minH);
    y += h + kGap;
  }
};

inline Layout computeLayout(int windowW, int windowH, bool advancedOpen,
                            int scrollY = 0) {
  Builder b;
  b.layout.windowW = windowW;
  b.layout.windowH = windowH;
  b.innerW = kSidebarW - kPad * 2;
  b.colW = (b.innerW - kGap) / 2;
  b.y = kTitleH;

  b.header(SEC_CLIENT, "Client / Attach");
  b.full(PROCESSES, kComboH, "processes", "", 24, kComboDropH);
  b.pair(REFRESH, ATTACH, kBtnH, "refresh", "Refresh", "attach", "Attach", 26);
  b.full(STATUS, 40, "attach-status", "", 32);

  b.y += 6;
  b.header(SEC_ROUTE, "Route & Flight");
  b.full(MAP_SELECT, kComboH, "map", "", 24, kComboDropH);
  b.pair(LOOP_DRAW, LOOP_LOAD, kBtnH, "draw-loop", "Draw loop", "load-loop",
         "Load loop", 26);
  b.pair(LOOP_SAVE, LOOP_CLEAR, kBtnH, "save-loop", "Save loop", "clear-loop",
         "Clear loop", 26);
  b.pair(HILLSBRAD, SHOLAZAR, kBtnH, "hillsbrad", "Hillsbrad loop", "sholazar",
         "Sholazar fly", 26);
  b.pair(LEVEL_FLIGHT_Z, SAVE_LEVELED, kBtnH, "level-z", "Level flight Z",
         "save-leveled", "Save leveled XML", 22);
  b.full(SMOOTH_FLIGHT, kCheckH, "smooth-flight", "Smooth flight (WoW / DLL)",
         20);
  b.full(AVOID_MOBS, kCheckH, "avoid-mobs", "Avoid mobs", 20);

  b.y += 6;
  b.header(SEC_GATHER, "Gathering & Profession");
  b.pair(TOGGLE_HERBS, TOGGLE_MINING, kCheckH, "herbs", "Herbs", "mining",
         "Mining", 20);
  b.pair(TOGGLE_CHESTS, TOGGLE_SKIN, kCheckH, "chests", "Chests", "skinning",
         "Skinning", 20);
  b.full(DLL_HARVEST, kCheckH, "dll-harvest", "DLL harvesting", 20);
  b.pair(GATHER, STOP, 32, "gather", "Start gathering", "stop", "Stop / F8", 28);
  b.full(MOVEMENT, 56, "movement-status", "", 40);

  b.y += 6;
  b.header(SEC_OVERLAY, "Overlay & Map");
  b.full(OVERLAY, kCheckH, "overlay", "In-game overlay (selected client)", 20);
  b.full(INGAME_PATH, kCheckH, "ingame-path", "In-game path (DLL)", 20);
  b.full(OVERLAY_RANGE, kComboH, "overlay-range", "", 24, kComboDropH);
  b.full(SHOW_NPCS, kCheckH, "show-npcs", "Show nearby NPC IDs", 20);
  b.full(SHOW_NAVMESH, kCheckH, "show-navmesh", "Show Navmesh Wireframe", 20);
  b.full(WORLDMAP_MODE, kComboH, "worldmap", "", 24, kComboDropH);
  b.full(TRAIL_HISTORY, kComboH, "trail", "", 24, kComboDropH);
  b.add(CENTER_LIVE, kPad, b.y, b.colW, kBtnH, true, "center", "Centre on player",
        26);
  b.add(ZOOM_IN, kPad + b.colW + kGap, b.y, (b.colW - kGap) / 2, kBtnH, true,
        "zoom-in", "Zoom in", 26);
  b.add(ZOOM_OUT, kPad + b.colW + kGap + (b.colW - kGap) / 2 + kGap, b.y,
        (b.colW - kGap) / 2, kBtnH, true, "zoom-out", "Zoom out", 26);
  b.y += kBtnH + kGap;

  b.y += 6;
  b.header(SEC_DIAG, "Diagnostics / Log");
  b.full(EXPORT, 30, "export", "Export diagnostics", 26);
  b.full(ROUTE, 48, "route-status", "", 36);
  b.full(ADVANCED, kBtnH, "advanced", "Advanced", 26);

  if (advancedOpen) {
    b.y += 6;
    b.header(SEC_ADVANCED, "Advanced");
    b.full(DETACH, kBtnH, "detach", "Detach selected", 26);
    b.add(LABEL_INTERACT, kPad, b.y, 72, kEditH, true, "interact-label",
          "Interact", 18);
    b.add(INTERACT_KEY, kPad + 76, b.y, 72, kEditH, true, "interact-key", "", 22);
    b.add(LABEL_MOUNT, kPad + 160, b.y, 64, kEditH, true, "mount-label", "Mount",
          18);
    b.add(MOUNT_KEY, kPad + 228, b.y, 72, kEditH, true, "mount-key", "", 22);
    b.y += kEditH + kGap;
    b.full(ROSTER, 72, "roster", "", 64);
    const int editW = (b.innerW - kGap * 2) / 3;
    for (int i = 0; i < 6; ++i) {
      const int col = i % 3;
      const int row = i / 3;
      b.add(300 + i, kPad + col * (editW + kGap), b.y + row * (kEditH + kGap),
            editW, kEditH, true, "coord", "", 22);
    }
    b.y += 2 * (kEditH + kGap);
    b.full(LIVE_START, kBtnH, "live-start", "Use selected client's position", 26);
    b.full(LIVE_END, kBtnH, "live-end", "Use selected client's position", 26);
    b.pair(PLAN, SAMPLE, kBtnH, "plan", "Calculate route", "sample",
           "Sample route", 26);
    b.full(MOVE, kBtnH, "move", "Start move (5s)", 26);
    b.full(DPS, kBtnH, "dps", "Start Marrowgar DPS (5s)", 26);
  } else {
    b.add(SEC_ADVANCED, 0, 0, 1, 1, false, "advanced-header", "", 1);
    b.add(DETACH, 0, 0, 1, 1, false, "detach", "Detach selected", 1);
    b.add(LABEL_INTERACT, 0, 0, 1, 1, false, "interact-label", "Interact", 1);
    b.add(INTERACT_KEY, 0, 0, 1, 1, false, "interact-key", "", 1);
    b.add(LABEL_MOUNT, 0, 0, 1, 1, false, "mount-label", "Mount", 1);
    b.add(MOUNT_KEY, 0, 0, 1, 1, false, "mount-key", "", 1);
    b.add(ROSTER, 0, 0, 1, 1, false, "roster", "", 1);
    for (int i = 0; i < 6; ++i)
      b.add(300 + i, 0, 0, 1, 1, false, "coord", "", 1);
    b.add(LIVE_START, 0, 0, 1, 1, false, "live-start",
          "Use selected client's position", 1);
    b.add(LIVE_END, 0, 0, 1, 1, false, "live-end",
          "Use selected client's position", 1);
    b.add(PLAN, 0, 0, 1, 1, false, "plan", "Calculate route", 1);
    b.add(SAMPLE, 0, 0, 1, 1, false, "sample", "Sample route", 1);
    b.add(MOVE, 0, 0, 1, 1, false, "move", "Start move (5s)", 1);
    b.add(DPS, 0, 0, 1, 1, false, "dps", "Start Marrowgar DPS (5s)", 1);
  }

  b.layout.contentH = b.y + kPad;
  const int viewTop = kTitleH;
  const int viewBottom = std::max(viewTop + 80, windowH - kStatusBarH);
  const int viewH = viewBottom - viewTop;
  b.layout.maxScroll = std::max(0, b.layout.contentH - viewBottom);
  b.layout.scrollY = std::max(0, std::min(scrollY, b.layout.maxScroll));
  b.layout.viewport = {0, viewTop, kSidebarW, viewH};
  b.layout.sidebar = {0, 0, kSidebarW, windowH - kStatusBarH};
  b.layout.statusBar = {0, windowH - kStatusBarH, windowW, kStatusBarH};
  b.layout.canvas = {kSidebarW + 8, 8, std::max(160, windowW - kSidebarW - 16),
                     std::max(160, windowH - kStatusBarH - 16)};

  for (auto &item : b.layout.items) {
    if (!item.visible)
      continue;
    item.rect.y -= b.layout.scrollY;
    const bool inView = item.rect.bottom() > viewTop && item.rect.y < viewBottom;
    item.visible = inView && item.rect.y >= viewTop &&
                   item.rect.bottom() <= viewBottom;
  }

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
  b.layout.items.back().sidebar = false;
  b.add(OVERLAY_STATUS, windowW / 2, statusY, std::max(160, windowW / 2 - 12), 20,
        true, "overlay-status", "", 16, 0, false);
  b.layout.items.back().sidebar = false;
  return b.layout;
}

inline const Item *findItem(const Layout &layout, int id) {
  for (const auto &item : layout.items)
    if (item.id == id)
      return &item;
  return nullptr;
}
} // namespace ui
