#include "ui_layout.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {
struct Case {
  int w, h;
  bool advanced;
  int scroll;
  double scale;
  const char *name;
};

void fail(const std::string &message) {
  std::cerr << "ui_layout_test: " << message << "\n";
  std::exit(1);
}

void checkLayout(const Case &c) {
  const ui::Layout layout =
      ui::computeLayout(c.w, c.h, c.advanced, c.scroll);
  if (layout.canvas.w < 160 || layout.canvas.h < 160)
    fail(std::string(c.name) + " canvas too small");
  if (ui::overlaps(layout.sidebar, layout.canvas))
    fail(std::string(c.name) + " sidebar overlaps canvas");
  if (ui::overlaps(layout.statusBar, layout.canvas) &&
      layout.canvas.bottom() > layout.statusBar.y)
    fail(std::string(c.name) + " canvas overlaps status bar");

  std::vector<const ui::Item *> visible;
  bool sawHarvest = false;
  for (const auto &item : layout.items) {
    if (item.id == ui::DLL_HARVEST && item.visible)
      sawHarvest = true;
    if (!item.visible)
      continue;
    if (item.rect.w <= 0 || item.rect.h <= 0)
      fail(std::string(c.name) + " non-positive size for " + item.name);
    if (item.rect.h < item.minH)
      fail(std::string(c.name) + " clipped height for " + item.name);
    if (item.label && item.label[0] && item.rect.w < item.minW)
      fail(std::string(c.name) + " clipped label for " + item.name);
    const ui::Rect window{0, 0, c.w, c.h};
    if (!ui::contains(window, item.rect))
      fail(std::string(c.name) + " " + item.name + " leaves the window");
    if (item.sidebar && !ui::contains(layout.viewport, item.rect) &&
        item.id != ui::CANVAS)
      fail(std::string(c.name) + " " + item.name + " leaves the sidebar viewport");
    if (item.id == ui::CANVAS && !ui::contains(window, item.rect))
      fail(std::string(c.name) + " canvas leaves the window");
    visible.push_back(&item);

    const ui::Rect scaled = ui::scaledRect(item.rect, c.scale);
    if (scaled.w <= 0 || scaled.h <= 0)
      fail(std::string(c.name) + " scaled size collapsed for " + item.name);
  }
  if (!c.advanced && c.scroll == 0 && c.h >= ui::kDefaultH && !sawHarvest)
    fail(std::string(c.name) + " DLL harvesting checkbox is not visible");
  if (c.scroll == 0 && !sawHarvest && c.h >= 860)
    fail(std::string(c.name) + " DLL harvesting checkbox missing at rest");

  for (size_t i = 0; i < visible.size(); ++i) {
    for (size_t j = i + 1; j < visible.size(); ++j) {
      if (ui::overlaps(visible[i]->rect, visible[j]->rect))
        fail(std::string(c.name) + " overlap " + visible[i]->name + " / " +
             visible[j]->name);
      if (ui::overlaps(ui::scaledRect(visible[i]->rect, c.scale),
                       ui::scaledRect(visible[j]->rect, c.scale)))
        fail(std::string(c.name) + " scaled overlap " + visible[i]->name +
             " / " + visible[j]->name);
    }
  }
}

void checkRequiredIds() {
  const ui::Layout layout =
      ui::computeLayout(ui::kDefaultW, ui::kDefaultH, true, 0);
  const int ids[] = {ui::PROCESSES,     ui::REFRESH,      ui::ATTACH,
                     ui::MAP_SELECT,    ui::TOGGLE_HERBS, ui::TOGGLE_MINING,
                     ui::TOGGLE_CHESTS, ui::TOGGLE_SKIN,  ui::DLL_HARVEST,
                     ui::LOOP_DRAW,     ui::LOOP_LOAD,    ui::LOOP_SAVE,
                     ui::LOOP_CLEAR,    ui::HILLSBRAD,    ui::SHOLAZAR,
                     ui::LEVEL_FLIGHT_Z,ui::SAVE_LEVELED, ui::SMOOTH_FLIGHT,
                     ui::AVOID_MOBS,    ui::GATHER,       ui::STOP,
                     ui::EXPORT,        ui::ADVANCED,     ui::STATUS,
                     ui::ROUTE,         ui::MOVEMENT,     ui::MESH,
                     ui::CANVAS,        ui::OVERLAY,      ui::INGAME_PATH,
                     ui::OVERLAY_RANGE, ui::SHOW_NPCS,    ui::SHOW_NAVMESH,
                     ui::WORLDMAP_MODE, ui::TRAIL_HISTORY,ui::CENTER_LIVE,
                     ui::ZOOM_IN,       ui::ZOOM_OUT};
  for (int id : ids) {
    const ui::Item *item = ui::findItem(layout, id);
    if (!item)
      fail("missing control id " + std::to_string(id));
  }
  const ui::Item *harvest = ui::findItem(layout, ui::DLL_HARVEST);
  if (!harvest || std::string(harvest->label) != "DLL harvesting")
    fail("DLL harvesting label missing");
}
} // namespace

int main() {
  checkRequiredIds();
  const int sizes[][2] = {{ui::kDefaultW, ui::kDefaultH},
                          {ui::kMinW, ui::kMinH},
                          {1280, 720},
                          {1440, 900},
                          {1920, 1080},
                          {1100, 700},
                          {1600, 900}};
  const double scales[] = {1.0, 1.25, 1.5};
  for (const auto &size : sizes) {
    for (bool advanced : {false, true}) {
      for (double scale : scales) {
        Case rest{size[0], size[1], advanced, 0, scale, "rest"};
        checkLayout(rest);
        const ui::Layout probe =
            ui::computeLayout(size[0], size[1], advanced, 0);
        if (probe.maxScroll > 0) {
          Case mid{size[0], size[1], advanced, probe.maxScroll / 2, scale,
                   "mid-scroll"};
          checkLayout(mid);
          Case end{size[0], size[1], advanced, probe.maxScroll, scale,
                   "end-scroll"};
          checkLayout(end);
        }
      }
    }
  }
  std::cout << "ui_layout_test: ok\n";
  return 0;
}
