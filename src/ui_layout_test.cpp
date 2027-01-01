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
#include "ui_layout.h"
#include <iostream>
#include <string>
#include <vector>

namespace {
void fail(const std::string &message) {
  std::cerr << "ui_layout_test: " << message << "\n";
  std::exit(1);
}

void checkLayout(int w, int h, int tab, double scale, const char *name) {
  const ui::Layout layout = ui::computeLayout(w, h, tab, true);
  if (layout.canvas.w < 160 || layout.canvas.h < 160)
    fail(std::string(name) + " canvas too small");
  if (ui::overlaps(layout.sidebar, layout.canvas))
    fail(std::string(name) + " sidebar overlaps canvas");
  if (layout.canvas.bottom() > layout.statusBar.y)
    fail(std::string(name) + " canvas overlaps status bar");
  if (layout.contentBottom > layout.statusBar.y)
    fail(std::string(name) + " tab content needs scrolling");

  std::vector<const ui::Item *> visible;
  if (layout.cards.size() != 4 || layout.cards.back().bottom() > layout.statusBar.y)
    fail("card count or bounds");
  for (size_t i=1; i<4; ++i)
    if (layout.cards[i].y-layout.cards[i-1].bottom()!=12)
      fail("card spacing");
  bool sawHarvest = false;
  for (const auto &item : layout.items) {
    if (item.id == ui::DLL_HARVEST && item.visible)
      sawHarvest = true;
    if (!item.visible)
      continue;
    if (item.rect.w <= 0 || item.rect.h <= 0)
      fail(std::string(name) + " non-positive size for " + item.name);
    if (item.rect.h < item.minH)
      fail(std::string(name) + " clipped height for " + item.name);
    if (item.label && item.label[0] && item.rect.w < item.minW)
      fail(std::string(name) + " clipped label for " + item.name);
    const ui::Rect window{0, 0, w, h};
    if (!ui::contains(window, item.rect))
      fail(std::string(name) + " " + item.name + " leaves the window");
    if (item.sidebar && item.rect.bottom() > layout.statusBar.y)
      fail(std::string(name) + " " + item.name + " enters the status bar");
    visible.push_back(&item);
    const ui::Rect scaled = ui::scaledRect(item.rect, scale);
    if (scaled.w <= 0 || scaled.h <= 0)
      fail(std::string(name) + " scaled size collapsed for " + item.name);
  }
  if (!sawHarvest)
    fail(std::string(name) + " DLL harvesting checkbox is not visible");

  for (size_t i = 0; i < visible.size(); ++i) {
    for (size_t j = i + 1; j < visible.size(); ++j) {
      if (ui::overlaps(visible[i]->rect, visible[j]->rect))
        fail(std::string(name) + " overlap " + visible[i]->name + " / " +
             visible[j]->name);
      if (ui::overlaps(ui::scaledRect(visible[i]->rect, scale),
                       ui::scaledRect(visible[j]->rect, scale)))
        fail(std::string(name) + " scaled overlap " + visible[i]->name + " / " +
             visible[j]->name);
    }
  }
}

void checkRequiredIds() {
  const int ids[] = {ui::PROCESSES,      ui::REFRESH,       ui::ATTACH,
                     ui::MAP_SELECT,     ui::TOGGLE_HERBS,  ui::TOGGLE_MINING,
                     ui::TOGGLE_CHESTS,  ui::TOGGLE_SKIN,   ui::DLL_HARVEST,
                     ui::LOOP_DRAW,      ui::LOOP_LOAD,     ui::LOOP_SAVE,
                     ui::LOOP_CLEAR,
                     ui::LEVEL_FLIGHT_Z, ui::SAVE_LEVELED,  ui::SMOOTH_FLIGHT,
                     ui::REVIVE,        ui::GATHER,        ui::STOP,
                     ui::EXPORT,         ui::STATUS,
                     ui::ROUTE,          ui::MOVEMENT,      ui::MESH,
                     ui::CANVAS,         ui::OVERLAY,       ui::INGAME_PATH,
                     ui::OVERLAY_RANGE,  ui::SHOW_NPCS,     ui::SHOW_NAVMESH,
                     ui::WORLDMAP_MODE,  ui::TRAIL_HISTORY, ui::CENTER_LIVE,
                     ui::DETACH,
                     ui::ROSTER, ui::ACTIVITY,

                     ui::INTERACT_KEY,  ui::MOUNT_KEY,
                     ui::TAB_GATHER,     ui::TAB_ROUTE,     ui::TAB_MAP,
                     ui::TAB_DIAG};
  for (int id : ids) {
    bool found = false;
    for (int tab = 0; tab < ui::TabCount; ++tab) {
      const ui::Layout layout =
          ui::computeLayout(ui::kDefaultW, ui::kDefaultH, tab, true);
      const ui::Item *item = ui::findItem(layout, id);
      if (item && item->visible)
        found = true;
    }
    if (!found)
      fail("control id " + std::to_string(id) + " is not visible on any tab");
  }
  const ui::Layout gather =
      ui::computeLayout(ui::kDefaultW, ui::kDefaultH, ui::TabGather, true);
  const ui::Item *harvest = ui::findItem(gather, ui::DLL_HARVEST);
  if (!harvest || std::string(harvest->label) != "DLL harvesting")
    fail("DLL harvesting label missing");
  const ui::Item *revive = ui::findItem(gather, ui::REVIVE);
  if (!revive || !revive->visible || std::string(revive->label) != "Corpse run")
    fail("Corpse run checkbox missing");
}
} // namespace

int main() {
  checkRequiredIds();
  const int sizes[][2] = {{ui::kDefaultW, ui::kDefaultH},
                          {ui::kMinW, ui::kMinH},
                          {1280, 720}, {1280,844}, {1280,845},
                          {1440, 900},
                          {1920, 1080},
                          {1600, 900}};
  const double scales[] = {0.75, 1.0, 1.25, 1.5};
  for (const auto &size : sizes) {
    for (int tab = 0; tab < ui::TabCount; ++tab) {
      for (double scale : scales)
        checkLayout(size[0], size[1], tab, scale, "tab");
    }
  }
  std::cout << "ui_layout_test: ok\n";
  return 0;
}
