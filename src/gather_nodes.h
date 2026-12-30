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
#include "navigation.h"
#include <algorithm>
#include <cstdint>
#include <cstring>

// Static 3.3.5a harvestable GameObject entries. Herbs and mineral veins are
// GameObject type 3 (Chest). Alternate spawn IDs used by the same node are
// included so private-server databases still match.
enum class GatherProfession { Herbalism = 0, Mining = 1, Both = 2 };
enum class NodeKind { None = 0, Herb = 1, Vein = 2, Chest = 3, Skin = 4 };

struct GatherFilter {
  bool herbs = true;
  bool mining = true;
  bool chests = false;
  bool skinning = false;
};

struct GatherSkills {
  bool readable = false;
  int herbalism = 0;
  int mining = 0;
  int skinning = 0;
};

inline GatherFilter filterFromProfession(GatherProfession profession) {
  GatherFilter filter;
  filter.herbs = profession == GatherProfession::Herbalism ||
                 profession == GatherProfession::Both;
  filter.mining = profession == GatherProfession::Mining ||
                  profession == GatherProfession::Both;
  filter.chests = false;
  filter.skinning = false;
  return filter;
}

struct GatherNodeInfo {
  uint32_t entry = 0;
  NodeKind kind = NodeKind::None;
  const char *name = "";
};

inline constexpr uint32_t herbEntries[] = {
    1617,  1618,  1619,  1620,  1621,  1622,  1623,  1624,  1628,  2041,
    2042,  2043,  2044,  2045,  2046,  2866,  3724,  3725,  3726,  3727,
    3729,  3730,  142140, 142141, 142142, 142143, 142144, 142145, 176583,
    176584, 176586, 176587, 176588, 176589, 176636, 176637, 176638, 176639,
    176640, 176641, 176642, 181166, 181270, 181271, 181275, 181276, 181277,
    181278, 181279, 181280, 181281, 183043, 183044, 183045, 183046, 185881,
    189973, 190169, 190170, 190171, 190172, 190173, 190175, 190176, 191019,
    191303};

inline constexpr uint32_t veinEntries[] = {
    324,    1610,   1667,   1731,   1732,   1733,   1734,   1735,   2040,
    2047,   2054,   2055,   2653,   3763,   3764,   19903,  73940,  73941,
    103711, 103713, 123309, 123310, 123848, 150080, 150081, 150082, 165658,
    175404, 176643, 177388, 180215, 181248, 181249, 181555, 181556, 181557,
    181569, 185877, 189978, 189979, 189980, 189981, 191133};

inline const char *herbName(uint32_t entry) {
  switch (entry) {
  case 1617:
  case 3725:
    return "Silverleaf";
  case 1618:
  case 3724:
    return "Peacebloom";
  case 1619:
  case 3726:
    return "Earthroot";
  case 1620:
  case 3727:
    return "Mageroyal";
  case 1621:
  case 3729:
    return "Briarthorn";
  case 1622:
  case 3730:
    return "Bruiseweed";
  case 1623:
    return "Wild Steelbloom";
  case 1624:
    return "Kingsblood";
  case 1628:
    return "Grave Moss";
  case 2041:
    return "Liferoot";
  case 2042:
    return "Fadeleaf";
  case 2043:
    return "Khadgar's Whisker";
  case 2044:
    return "Wintersbite";
  case 2045:
    return "Stranglekelp";
  case 2046:
    return "Goldthorn";
  case 2866:
    return "Firebloom";
  case 142140:
    return "Purple Lotus";
  case 142141:
  case 176642:
    return "Arthas' Tears";
  case 142142:
  case 176636:
    return "Sungrass";
  case 142143:
  case 183046:
    return "Blindweed";
  case 142144:
    return "Ghost Mushroom";
  case 142145:
  case 176637:
    return "Gromsblood";
  case 176583:
  case 176638:
    return "Golden Sansam";
  case 176584:
  case 176639:
    return "Dreamfoil";
  case 176586:
  case 176640:
    return "Mountain Silversage";
  case 176587:
  case 176641:
    return "Plaguebloom";
  case 176588:
    return "Icecap";
  case 176589:
    return "Black Lotus";
  case 181166:
    return "Bloodthistle";
  case 181270:
  case 183044:
    return "Felweed";
  case 181271:
  case 183045:
    return "Dreaming Glory";
  case 181275:
  case 183043:
    return "Ragveil";
  case 181276:
    return "Flame Cap";
  case 181277:
    return "Terocone";
  case 181278:
    return "Ancient Lichen";
  case 181279:
    return "Netherbloom";
  case 181280:
    return "Nightmare Vine";
  case 181281:
    return "Mana Thistle";
  case 185881:
    return "Netherdust Bush";
  case 189973:
    return "Goldclover";
  case 190169:
    return "Tiger Lily";
  case 190170:
    return "Talandra's Rose";
  case 190171:
    return "Lichbloom";
  case 190172:
    return "Icethorn";
  case 190173:
  case 190175:
    return "Frozen Herb";
  case 190176:
    return "Frost Lotus";
  case 191019:
    return "Adder's Tongue";
  case 191303:
    return "Firethorn";
  default:
    return "";
  }
}

inline const char *veinName(uint32_t entry) {
  switch (entry) {
  case 324:
  case 150082:
  case 176643:
    return "Small Thorium Vein";
  case 1610:
  case 1667:
    return "Incendicite Mineral Vein";
  case 1731:
  case 2055:
  case 3763:
  case 103713:
  case 181248:
    return "Copper Vein";
  case 1732:
  case 2054:
  case 3764:
  case 103711:
  case 181249:
    return "Tin Vein";
  case 1733:
  case 73940:
    return "Silver Vein";
  case 1734:
  case 73941:
  case 150080:
    return "Gold Vein";
  case 1735:
    return "Iron Deposit";
  case 2040:
  case 123310:
    return "Mithril Deposit";
  case 2047:
  case 123309:
  case 150081:
    return "Truesilver Deposit";
  case 2653:
    return "Lesser Bloodstone Deposit";
  case 19903:
    return "Indurium Mineral Vein";
  case 123848:
  case 177388:
    return "Ooze Covered Thorium Vein";
  case 165658:
    return "Dark Iron Deposit";
  case 175404:
    return "Rich Thorium Vein";
  case 180215:
    return "Hakkari Thorium Vein";
  case 181555:
    return "Fel Iron Deposit";
  case 181556:
    return "Adamantite Deposit";
  case 181557:
    return "Khorium Vein";
  case 181569:
    return "Rich Adamantite Deposit";
  case 185877:
    return "Nethercite Deposit";
  case 189978:
    return "Cobalt Deposit";
  case 189979:
    return "Rich Cobalt Deposit";
  case 189980:
    return "Saronite Deposit";
  case 189981:
    return "Rich Saronite Deposit";
  case 191133:
    return "Titanium Vein";
  default:
    return "";
  }
}

inline bool containsEntry(const uint32_t *ids, size_t n, uint32_t entry) {
  return std::find(ids, ids + n, entry) != ids + n;
}

inline bool isHerbEntry(uint32_t entry) {
  return containsEntry(herbEntries, sizeof(herbEntries) / sizeof(herbEntries[0]),
                       entry);
}
inline bool isVeinEntry(uint32_t entry) {
  return containsEntry(veinEntries, sizeof(veinEntries) / sizeof(veinEntries[0]),
                       entry);
}

inline GatherNodeInfo lookupGatherNode(uint32_t entry) {
  if (isHerbEntry(entry))
    return {entry, NodeKind::Herb, herbName(entry)};
  if (isVeinEntry(entry))
    return {entry, NodeKind::Vein, veinName(entry)};
  return {};
}

inline bool professionAllows(GatherProfession profession, NodeKind kind) {
  if (kind == NodeKind::Herb)
    return profession == GatherProfession::Herbalism ||
           profession == GatherProfession::Both;
  if (kind == NodeKind::Vein)
    return profession == GatherProfession::Mining ||
           profession == GatherProfession::Both;
  return false;
}

inline bool filterAllows(const GatherFilter &filter, NodeKind kind) {
  if (kind == NodeKind::Herb)
    return filter.herbs;
  if (kind == NodeKind::Vein)
    return filter.mining;
  if (kind == NodeKind::Chest)
    return filter.chests;
  if (kind == NodeKind::Skin)
    return filter.skinning;
  return false;
}

// Minimum skill to gather. Unknown entries return 1 so a readable skill of 0
// still rejects them only when the profession itself is missing.
inline int herbRequiredSkill(uint32_t entry) {
  switch (entry) {
  case 1617:
  case 1618:
  case 3724:
  case 3725:
    return 1;
  case 1619:
  case 3726:
    return 15;
  case 1620:
  case 3727:
    return 50;
  case 1621:
  case 3729:
    return 70;
  case 2045:
    return 85;
  case 1622:
  case 3730:
    return 100;
  case 1623:
    return 115;
  case 1628:
    return 120;
  case 1624:
    return 125;
  case 2041:
    return 150;
  case 2042:
    return 160;
  case 2046:
    return 170;
  case 2043:
    return 185;
  case 2044:
    return 195;
  case 2866:
    return 205;
  case 142140:
    return 210;
  case 142141:
  case 176642:
    return 220;
  case 142142:
  case 176636:
    return 230;
  case 142143:
  case 183046:
    return 235;
  case 142144:
    return 245;
  case 142145:
  case 176637:
    return 250;
  case 176583:
  case 176638:
    return 260;
  case 176584:
  case 176639:
    return 270;
  case 176586:
  case 176640:
    return 280;
  case 176587:
  case 176641:
    return 285;
  case 176588:
    return 290;
  case 176589:
  case 181270:
  case 183044:
  case 181166:
    return 300;
  case 181271:
  case 183045:
    return 315;
  case 181275:
  case 181276:
  case 183043:
    return 325;
  case 181277:
    return 325;
  case 181278:
    return 340;
  case 181279:
  case 189973:
    return 350;
  case 181280:
    return 365;
  case 181281:
  case 190169:
    return 375;
  case 190170:
    return 385;
  case 191019:
    return 400;
  case 190171:
    return 400;
  case 190172:
    return 435;
  case 190176:
    return 450;
  case 191303:
    return 360;
  default:
    return 1;
  }
}

inline int veinRequiredSkill(uint32_t entry) {
  switch (entry) {
  case 1731:
  case 2055:
  case 3763:
  case 103713:
  case 181248:
    return 1;
  case 1732:
  case 2054:
  case 3764:
  case 103711:
  case 181249:
    return 65;
  case 1733:
  case 73940:
    return 75;
  case 1735:
    return 125;
  case 1734:
  case 73941:
  case 150080:
    return 155;
  case 2040:
  case 123310:
    return 175;
  case 2047:
  case 123309:
  case 150081:
  case 165658:
    return 230;
  case 324:
  case 150082:
  case 176643:
  case 123848:
  case 177388:
    return 245;
  case 175404:
  case 180215:
    return 275;
  case 181555:
    return 300;
  case 181556:
    return 325;
  case 181569:
  case 189978:
    return 350;
  case 181557:
    return 375;
  case 189979:
    return 375;
  case 189980:
    return 400;
  case 189981:
    return 425;
  case 191133:
    return 450;
  default:
    return 1;
  }
}

inline int skinningRequiredSkill(int level) {
  if (level <= 10)
    return 1;
  if (level <= 20)
    return (level - 10) * 10;
  return level * 5;
}

inline bool skillAllows(const GatherSkills &skills, NodeKind kind, uint32_t entry,
                        int unitLevel) {
  if (!skills.readable)
    return true;
  if (kind == NodeKind::Herb)
    return skills.herbalism > 0 && skills.herbalism >= herbRequiredSkill(entry);
  if (kind == NodeKind::Vein)
    return skills.mining > 0 && skills.mining >= veinRequiredSkill(entry);
  if (kind == NodeKind::Skin)
    return skills.skinning > 0 &&
           skills.skinning >= skinningRequiredSkill(unitLevel);
  return true;
}

inline bool isHarvestSpell(uint32_t spell) {
  switch (spell) {
  case 2366:
  case 2368:
  case 3570:
  case 11993:
  case 28695:
  case 50300:
  case 2575:
  case 2576:
  case 3564:
  case 10248:
  case 29354:
  case 50310:
  case 8613:
  case 8617:
  case 8618:
  case 10768:
  case 32678:
  case 50305:
    return true;
  default:
    return false;
  }
}

// GAMEOBJECT_FLAGS / DYNAMIC / BYTES_1 from the 12340 descriptor dump.
constexpr uint32_t goFlagInUse = 0x1;
constexpr uint32_t goFlagLocked = 0x2;
constexpr uint32_t goFlagNotSelectable = 0x10;
constexpr uint32_t goDynNoInteract = 0x4;
constexpr uint8_t goStateReady = 1;
constexpr uint8_t goTypeChest = 3;
constexpr uint32_t unitFlagSkinnable = 0x04000000;
constexpr uint32_t unitDynLootable = 0x0001;
constexpr uint32_t unitDynTapped = 0x0004;
constexpr uint32_t unitDynTappedByPlayer = 0x0008;
constexpr uint32_t unitDynDead = 0x0020;

struct GameObjectView {
  uint32_t type = 0, entry = 0, displayId = 0, flags = 0, dynamicFlags = 0;
  uint8_t state = 0, goType = 0;
  uint64_t guid = 0, transportGuid = 0;
  Position position{};
  bool positioned = false;
};

inline bool gameObjectReady(const GameObjectView &o) {
  if (o.type != 5 || !o.guid || !o.positioned || o.transportGuid)
    return false;
  if (o.goType != goTypeChest)
    return false;
  if (o.flags & (goFlagNotSelectable | goFlagLocked | goFlagInUse))
    return false;
  if (o.dynamicFlags & goDynNoInteract)
    return false;
  // Ready chests are harvestable. A zero state is treated as spent.
  return o.state == goStateReady;
}

inline bool gameObjectHarvestable(const GameObjectView &o,
                                  GatherProfession profession) {
  if (!gameObjectReady(o))
    return false;
  auto info = lookupGatherNode(o.entry);
  return professionAllows(profession, info.kind);
}

inline NodeKind gameObjectKind(const GameObjectView &o,
                               const GatherFilter &filter) {
  if (!gameObjectReady(o))
    return NodeKind::None;
  auto info = lookupGatherNode(o.entry);
  if (info.kind == NodeKind::Herb || info.kind == NodeKind::Vein)
    return filterAllows(filter, info.kind) ? info.kind : NodeKind::None;
  if (filter.chests)
    return NodeKind::Chest;
  return NodeKind::None;
}

inline float gatherHorizontal(Position a, Position b) {
  float dx = a.x - b.x, dy = a.y - b.y;
  return std::sqrt(dx * dx + dy * dy);
}

inline float gatherDistance3d(Position a, Position b) {
  float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}
