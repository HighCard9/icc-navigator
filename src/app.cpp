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
#define UNICODE
#define _UNICODE
#include "windows_client.h"
#include "corpse_run.h"
#include "map_profiles.h"
#include "map_view.h"
#include "movement.h"
#include "motion_controller.h"
#include "wasd_steering.h"
#include "live_reroute.h"
#include "windows_input.h"
#include "windows_bridge_input.h"
#include "windows_postmessage_input.h"
#include "background_messages.h"
#include "flame_trails.h"
#include "marrowgar.h"
#include "windows_overlay.h"
#include "gather.h"
#include "gather_defense.h"
#include "gatherer_profile.h"
#include "flight.h"
#include "smooth_flight.h"
#include "flight_level.h"
#include "harvest_bridge.h"
#include "recover_bridge.h"
#include "harvest_attach.h"
#include "harvest_retry.h"
#include "harvest_stop.h"
#include "gather_nodes.h"
#include "world_to_screen.h"
#include "patrol_loop.h"
#include "forward_guard.h"
#include "world_maps.h"
#include "windows_world_map.h"
#include "outdoor_recovery.h"
#include "navigator_log.h"
#include "routed_patrol.h"
#include "movement_diag.h"
#include "build_info.h"
#include "vmap_collision.h"
#include "terrain.h"
#include "world.h"
#include "corridor.h"
#include "flight_planner.h"
#include "mob_avoid.h"
#include "stop_hotkey.h"
#include "ui_layout.h"
#include <atomic>
#include <algorithm>
#include <thread>
#include <tuple>
#include <cmath>
#include <cwctype>
#include <commdlg.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <windowsx.h>

namespace fs = std::filesystem;
namespace {
constexpr int REFRESH = 101, ATTACH = 102, DETACH = 103, PROCESSES = 104,
              ROSTER = 105;
constexpr int LIVE_START = 120, LIVE_END = 121, PLAN = 122, SAMPLE = 123,
              EXPORT = 124, ZOOM_IN = 125, ZOOM_OUT = 126, MAP_SELECT = 127,
              MOVE = 128, STOP = 129, STOP_HOTKEY = 130, MOVE_MODE = 131,
              CENTER_LIVE = 132, SHOW_NPCS = 133, TRAIL_HISTORY = 134,
              DPS = 135, OVERLAY = 136, OVERLAY_RANGE = 137,
              GATHER = 138, GATHER_STOP = 139, LOOP_DRAW = 140, LOOP_CLEAR = 141,
              LOOP_SAVE = 142, LOOP_LOAD = 143, HILLSBRAD = 144,
              PROFESSION = 145, INTERACT_KEY = 146, WORLDMAP_MODE = 147,
              SHOW_NAVMESH = 148, SMOOTH_FLIGHT = 149, ADVANCED = 150,
              INGAME_PATH = 151, TOGGLE_HERBS = 152, TOGGLE_MINING = 153,
              TOGGLE_CHESTS = 154, TOGGLE_SKIN = 155,
              MOUNT_KEY = 157, SHOLAZAR = 158, LEVEL_FLIGHT_Z = 159,
              SAVE_LEVELED = 160, DLL_HARVEST = 161, REVIVE = 162;
constexpr int SEC_CLIENT = 210, SEC_ROUTE = 211, SEC_GATHER = 212,
              SEC_OVERLAY = 213, SEC_DIAG = 214, SEC_CONTROLS = 215;
constexpr int LABEL_INTERACT = 216, LABEL_MOUNT = 217;
constexpr int TAB_GATHER = 220, TAB_ROUTE = 221, TAB_MAP = 222, TAB_DIAG = 223;
constexpr COLORREF BG = RGB(16, 19, 25), PANEL = RGB(26, 30, 38),
                   TEXT = RGB(229, 236, 245), MUTED = RGB(158, 175, 196),
                   CYAN = RGB(61, 214, 202), ORANGE = RGB(255, 181, 84);
HWND mainWindow, canvas, processCombo, roster, statusLabel, routeLabel,
    meshLabel, mapCombo, movementLabel, movementCombo, worldMapCombo, edits[6];
HFONT font, titleFont, smallFont;
HBRUSH bgBrush, panelBrush;
std::vector<ProcessChoice> choices;
std::vector<std::unique_ptr<WowClient>> clients;
NearbyHistory nearbyHistory;
FlameTrails flameTrails;
constexpr uint64_t trailDurations[] = {0, 3000, 5000, 8000, 12000, 20000};
uint64_t trailHistoryMs = 5000;
DWORD nearbyPid = 0;
bool showNpcs = false, overlayEnabled = false, ingamePathEnabled = true;
constexpr bool avoidMobs = true;
uint64_t mobRefreshAt = 0, lastMobReplanAt = 0;
std::vector<MobThreat> mobThreats;
GameOverlay gameOverlay;
float overlayRange = 5;
constexpr float overlayRanges[] = {5, 8, 10, 20, 30, 40};
uint64_t overlayPollAt = 0;
Navigation nav;
VmapCollision vmaps;
spatial::Terrain terrain;
spatial::World world;
spatial::Corridor flightCorridor;
VmapCollision plannerModels;
spatial::World plannerWorld;
spatial::FlightPathService flightPlanner;
spatial::FlightPlan activeFlightPlan;
spatial::ApproachProgress approachProgress;
spatial::PatrolEscape patrolEscape;
spatial::ForwardStall forwardStall;
uint64_t lastPlanRejectAt = 0, lastAvoidEventAt = 0;
spatial::WorldHit lastSpatialHit;
spatial::CorridorResult lastCorridor;
Position lastFlightPlanGoal{};
spatial::CorridorProgress corridorProgress;
uint64_t lastFlightPlanAt = 0, previousCruiseAt = 0;
uint64_t partialHoldUntil = 0;
bool flightPlanRequested = false;
RouteResult route;
int selectedMap = 0;
bool canvasPanning = false;
POINT canvasPanFrom{};
bool capturedStart = false, capturedEnd = false;
bool fillingCoordinates = false, hotkeyReady = false, hotkeyRegistered = false,
     inputReady = false;
bool backgroundInputReady = false, backgroundMouse = false;
bool wasdInputReady = false, backgroundWasd = true;
int selectedTab = ui::TabGather;
std::atomic<bool> keepaliveRun{false};
std::atomic<bool> movementActive{false};
std::atomic<bool> uiModal{false};
std::atomic<uint32_t> lastUiProgress{0};
HANDLE keepaliveThread = nullptr;
bool armed = false, moving = false;
bool followerStarted = false, dpsMode = false, dpsSawCombat = false;
bool gatherMode = false, drawingLoop = false;
bool gatherPostSteer = false;
WorldMapCatalog worldMaps;
WorldMapBitmaps worldMapBitmaps;
WorldMapMode worldMapMode = WorldMapMode::Auto;
bool showNavmesh = true;
ForwardGuard forwardGuard;
LiveReroute liveReroute;
OutdoorGroundRecovery outdoorGround;
OutdoorUnstick outdoorUnstick;
MotionController motion;
MotionCommand lastMotionCmd;
GatherController gather;
GatherDefense defense;
int pendingKey=0;
uint64_t pendingSince=0;
bool heldForHeal=false;
PatrolLoop patrol;
bool flyingRoute = false;
bool levelFlightZ = true;
bool restoreLevelAfterForge = false;
bool checkedForgeRoute = false;
GathererProfile rawFlyingProfile;
FlightCommand lastFlightCmd;
RoutedPatrolLoop routedPatrol;
MovementDiag moveDiag;
uint64_t unreachableSince = 0;
GatherPhase lastGatherPhase = GatherPhase::Idle;
int interactVk = 'G';
int mountVk = 0;
Position gatherGoal{};
bool gatherHasGoal = false;
uint64_t lastGatherClickLog = 0;
bool gatherClickProjected = false, gatherCameraValid = false;
float gatherClickX = 0, gatherClickY = 0, gatherCameraFov = 0;
Position gatherCameraPos{};
int gatherClickAttempt = 0;
std::wstring gatherClickDiag = L"dll harvest idle";
std::wstring harvestAttachDiag = L"dll harvest idle";
bool harvestViaDll = false, harvestBridgeStarted = false;
uint64_t harvestAttachAt = 0;
int harvestAttachFails = 0;
std::string narrow(const std::wstring &s);
std::wstring widen(const std::string &s);
const char *lastTurnMethod = "mouse";
float lastFacingDelta = 0;
uint64_t dllHarvestAt = 0, dllHarvestGuid = 0;
int dllHarvestResult = HarvestIdle;
int dllHarvestTries = 0;
bool dllHarvestRetry = false;
bool dllHarvestCancelRetry = false;
bool dllHarvestCastSeen = false;
DllHarvestRetryGate dllHarvestGate;
uint64_t lastJumpAt = 0;
HarvestStopGate harvestStop;
uint64_t harvestStopSampleAt = 0;
int lastCompletedHarvests = 0;
float lastSnapDist = 0;
std::string harvestStopDiag = "harvest stop idle";
marrowgar::Driver dpsDriver;
marrowgar::EscapeController dpsEscape;
marrowgar::HistoryGate dpsHistoryGate;
marrowgar::Plan dpsPlan;
uint64_t dpsPlanTime = 0, dpsBossGuid = 0;
uint64_t nearbyRequestAt = 0, nearbyPaintAt = 0;
bool dpsStorm = false;
size_t dpsWaypoint = 1;
DWORD movementPid = 0;
ULONGLONG countdownUntil = 0, lastGroundCheck = 0;
ULONGLONG mouseWarmupUntil = 0;
ULONGLONG lastMotionLog = 0;
Position warmupPosition;
uint64_t movementGuid = 0;
std::wstring movementStatus =
    L"Open Route to load or draw a loop.";
ForegroundInput keyboard;
BackgroundInput backgroundInput;
PostMessageWasdInput wasdInput;
BackgroundMouseProbe backgroundProbe;
WasdSteering wasdSteering;
bool movementWorkerReady() { return wasdInputReady; }
bool unfocusedMovement() { return true; }
bool outdoorLiveReroute() {
  return outdoorMapId(mapProfiles[selectedMap].id);
}
SmoothFlight smoothFlight;
bool lastSmooth = false, lastForeground = false;
bool foregroundFlight = false;
bool smoothMode() { return foregroundFlight || backgroundMouse; }
const char *movementModeName() {
  if (armed || moving ? backgroundMouse || foregroundFlight : lastSmooth)
    return "DLL control";
  return "Background WASD (PostMessage)";
}
RouteFollower follower;
MouseSteering mouseSteering;
bool postSteer() { return backgroundWasd || gatherPostSteer; }
void commandIdle() {
  if (postSteer())
    wasdInput.command(false, false, false);
  else if (backgroundMouse)
    backgroundInput.command(false, 0);
  else
    keyboard.command(false, 0);
}
void commandSteer(bool forward, int mousePixels, float facing, float headingError,
                  uint64_t now, bool faceOnly = false) {
  if (postSteer()) {
    auto keys = wasdSteering.step(facing, headingError, forward, faceOnly, now);
    wasdInput.command(keys.w, keys.a, keys.d);
  } else if (backgroundMouse)
    backgroundInput.command(forward, mousePixels);
  else
    keyboard.command(forward, mousePixels);
}
void commandFlightSteer(const FlightCommand &fly, const ClientState &state,
                        uint64_t now) {
  const float facing = state.facing;
  lastFlightCmd = fly;
  if (postSteer()) {
    auto keys =
        wasdSteering.step(facing, fly.headingError, fly.forward, false, now);
    wasdInput.commandFlight(keys.w, keys.a, keys.d, fly.ascend, fly.descend,
                            fly.back);
  } else if (smoothMode()) {
    auto out = smoothFlight.step(state, fly, now, foregroundFlight
        ? keyboard.mouseReady() : backgroundInput.mouseReady());
    if (foregroundFlight)
      keyboard.command(out.forward, out.dx, out.dy, out.up, out.down, out.back);
    else
      backgroundInput.command(out.forward, out.dx, out.dy, out.up, out.down, out.back);
    lastFlightCmd.forward = out.forward;
    lastFlightCmd.ascend = out.up;
    lastFlightCmd.descend = out.down;
  } else
    keyboard.command(fly.forward, 0);
}
void log(const std::wstring &s);
void pulseInteract() {
  if (postSteer())
    wasdInput.pulseInteract();
  else if (backgroundMouse)
    backgroundInput.pulseKey(interactVk);
  else
    keyboard.pulseInteract();
}
void clearDllHarvestState();
std::string harvestPoseDiag(const ClientState &state);
void pulseMount() {
  if (mountVk <= 0)
    return;
  if (postSteer())
    wasdInput.pulseMount();
  else if (backgroundMouse)
    backgroundInput.pulseKey(mountVk);
  else
    keyboard.pulseMount();
}
void noteHarvestWindow(uint64_t now) { moveDiag.beginHarvestWindow(now); }
bool dllHarvestChecked() {
  if (!mainWindow)
    return harvestViaDll;
  HWND box = GetDlgItem(mainWindow, DLL_HARVEST);
  if (!box)
    return harvestViaDll;
  return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED;
}
bool ensureHarvestBridge(WowClient &client, uint64_t now) {
  harvestViaDll = dllHarvestChecked();
  if (!harvestViaDll) {
    harvestAttachDiag = L"dll harvest off";
    return false;
  }
  if (backgroundInput.attachedTo(client.pid)) {
    harvestBridgeStarted = true;
    backgroundInput.heartbeat();
    return true;
  }
  if (backgroundMouse) {
    std::wstring error;
    if (backgroundInput.begin(client, error)) {
      harvestBridgeStarted = true;
      harvestAttachDiag = L"dll control attached. " + backgroundInput.attachReport();
      return true;
    }
    harvestAttachDiag = L"dll control attach failed: " + error;
    return false;
  }
  harvestBridgeStarted = false;
  const int fault = backgroundInput.fault();
  if (!harvestAttachDue(true, false, now, harvestAttachAt, harvestAttachFails))
    return false;
  harvestAttachAt = now;
  std::wstring error;
  if (backgroundInput.ensureHarvest(client, error)) {
    harvestAttachFails = 0;
    harvestBridgeStarted = true;
    harvestAttachDiag =
        L"dll harvest attached. " + backgroundInput.attachReport();
    log(harvestAttachDiag);
    moveDiag.event(now, "harvest", narrow(harvestAttachDiag));
    return true;
  }
  ++harvestAttachFails;
  harvestAttachDiag = L"dll harvest attach failed: " + error + L" " +
                      backgroundInput.attachReport() + L" fault=" +
                      widen(harvestAttachFaultName(fault)) + L" retry_ms=" +
                      std::to_wstring(harvestAttachRetryMs(harvestAttachFails));
  log(harvestAttachDiag);
  moveDiag.event(now, "harvest", narrow(harvestAttachDiag));
  navigatorLog().write("harvest", narrow(harvestAttachDiag));
  return false;
}
void harvestInteract(WowClient &client, const GatherCommand &cmd, uint64_t now) {
  (void)cmd;
  const bool casting = client.state.gatherValid &&
                       (client.state.castingSpellId ||
                        client.state.channelSpellId);
  if (casting) {
    dllHarvestCastSeen = true;
    return;
  }
  const uint64_t guid = gather.targetGuid();
  dllHarvestGate.noteTarget(guid);
  if (!guid) {
    clearDllHarvestState();
    return;
  }
  harvestViaDll = dllHarvestChecked();
  if (!harvestViaDll) {
    static uint64_t lastKeyHarvestAt = 0;
    if (!lastKeyHarvestAt || now - lastKeyHarvestAt >= 450) {
      pulseInteract();
      lastKeyHarvestAt = now;
      noteHarvestWindow(now);
      gatherClickDiag = L"interact key harvest";
      navigatorLog().write("harvest", "method interact-key");
      moveDiag.event(now, "harvest-attempt",
                     std::string("method interact-key guid ") +
                         std::to_string(guid) + harvestPoseDiag(client.state));
    }
    return;
  }
  ensureHarvestBridge(client, now);
  const bool bridgeReady = backgroundInput.attached();
  if (bridgeReady)
    backgroundInput.heartbeat();
  if (bridgeReady && dllHarvestGuid == guid && dllHarvestAt &&
      dllHarvestResult == HarvestIdle) {
    int polled = HarvestIdle;
    if (backgroundInput.harvestPoll(polled)) {
      dllHarvestResult = polled;
      dllHarvestGate.noteResult(dllHarvestResult);
      navigatorLog().write(
          "harvest",
          std::string("dll ack result ") + harvestDllResultName(dllHarvestResult) +
              " " + narrow(backgroundInput.harvestDetail()) +
              harvestPoseDiag(client.state));
    }
  }
  bool confirmed = false;
  bool timedOut = false;
  if (bridgeReady && dllHarvestGuid == guid && dllHarvestAt) {
    confirmed = dllHarvestResult == HarvestOk &&
                (client.state.lootOpen || dllHarvestCastSeen);
    timedOut = now - dllHarvestAt > 2500;
    if (confirmed && !client.state.lootOpen && !dllHarvestCastSeen)
      confirmed = false;
  }
  const bool cancelled = bridgeReady && dllHarvestGuid == guid &&
                         dllHarvestResult == HarvestOk && !dllHarvestCastSeen &&
                         dllHarvestAt && now - dllHarvestAt >= 600;
  if (cancelled && harvestStop.ready()) {
    dllHarvestRetry = true;
    dllHarvestCancelRetry = true;
    dllHarvestGate.retry = true;
    dllHarvestGate.guid = guid;
    dllHarvestGate.lastResult = HarvestOk;
    dllHarvestGate.lastCallAt = dllHarvestAt;
  }
  const bool firstDll = bridgeReady && (!dllHarvestAt || dllHarvestGuid != guid);
  const bool retryDue = dllHarvestGate.shouldIssue(
      guid, now, client.state.position, gather.targetPosition(), firstDll);
  const bool retryDll = bridgeReady && dllHarvestRetry &&
                        dllHarvestGuid == guid && retryDue;
  if ((firstDll || retryDll) && guid) {
    const bool cancelRetry = dllHarvestCancelRetry;
    dllHarvestRetry = false;
    dllHarvestCancelRetry = false;
    dllHarvestGate.retry = false;
    noteHarvestWindow(now);
    navigatorLog().write("harvest",
                         std::string("dll request guid ") + std::to_string(guid) +
                             " try " + std::to_string(dllHarvestTries + 1) +
                             " " + harvestStopDiag + harvestPoseDiag(client.state));
    dllHarvestGate.noteIssued(guid, now, client.state.position,
                              gather.targetPosition());
    backgroundInput.harvestGuid(guid, dllHarvestResult);
    if (dllHarvestResult == HarvestIdle)
      backgroundInput.harvestPoll(dllHarvestResult);
    gatherClickDiag = L"dll harvest call issued";
    navigatorLog().write(
        "harvest",
        std::string("dll ack result ") + harvestDllResultName(dllHarvestResult) +
            " " + narrow(backgroundInput.harvestDetail()) +
            harvestPoseDiag(client.state));
    dllHarvestGuid = guid;
    dllHarvestAt = now;
    dllHarvestCastSeen = false;
    ++dllHarvestTries;
    dllHarvestGate.noteResult(dllHarvestResult);
    const bool failed =
        dllHarvestResult != HarvestOk && dllHarvestResult != HarvestIdle;
    if (dllHarvestResult == HarvestIdle) {
      moveDiag.event(now, "harvest",
                     std::string("method dll guid ") + std::to_string(guid) +
                         " result pending " + harvestStopDiag +
                         harvestPoseDiag(client.state));
      return;
    }
    if (failed) {
      dllHarvestRetry = dllHarvestGate.retry;
      moveDiag.event(now, "harvest",
                     std::string("method dll guid ") + std::to_string(guid) +
                         " result " + harvestDllResultName(dllHarvestResult) +
                         " " + harvestStopDiag +
                         " retry pending after failed call " +
                         narrow(backgroundInput.harvestDetail()) +
                         harvestPoseDiag(client.state));
      return;
    }
    moveDiag.event(now, "harvest",
                   std::string("method dll guid ") + std::to_string(guid) +
                       " result " + harvestDllResultName(dllHarvestResult) +
                       " " + harvestStopDiag +
                       (cancelRetry ? " retry after cancelled gather" : "") +
                       " " + narrow(backgroundInput.harvestDetail()) +
                       harvestPoseDiag(client.state) + " path dll");
    return;
  }
  if (dllHarvestRetry)
    return;
  // A successful DLL call owns the harvest until the cast starts or the
  // retry window expires. Harvest never falls back to a camera right-click.
  if (bridgeReady && dllHarvestResult == HarvestOk && dllHarvestGuid == guid &&
      dllHarvestAt && !cancelled)
    return;
  if (cancelled && dllHarvestAt && now - dllHarvestAt < 600)
    return;
  const bool cancelRetry = cancelled;
  auto choice = chooseHarvestMethod(
      true, bridgeReady, dllHarvestResult, confirmed,
      timedOut || cancelRetry || !bridgeReady ||
          dllHarvestResult != HarvestOk);
  if (choice.usedDll && !choice.retryDll)
    return;
  if (cancelRetry)
    choice.result = "dll gather cancelled; no cast within 600 ms";
  static uint64_t lastRetryLog = 0;
  if (!lastRetryLog || now - lastRetryLog >= 500)
    navigatorLog().write("harvest",
                         std::string("dll retry ") + choice.result);
  lastRetryLog = now;
  dllHarvestRetry = bridgeReady;
  gatherClickDiag = L"dll harvest " + widen(choice.result);
}
void startAttack(uint64_t guid, uint64_t now) {
  if (!guid)
    return;
  if (!backgroundInput.attached()) {
    moveDiag.event(now, "combat", "startattack skipped; dll bridge unavailable");
    return;
  }
  backgroundInput.heartbeat();
  int result = HarvestIdle;
  backgroundInput.attackGuid(guid, result);
  navigatorLog().write("combat",
                       std::string("startattack guid ") + std::to_string(guid) +
                           " result " + harvestDllResultName(result));
  moveDiag.event(now, "combat",
                 std::string("startattack guid ") + std::to_string(guid) +
                     " result " + harvestDllResultName(result));
}
void pulseJump() {
  lastJumpAt = GetTickCount64();
  if (postSteer())
    wasdInput.pulseJump();
  else if (!backgroundMouse)
    keyboard.pulseJump();
}
void clearDllHarvestState() {
  dllHarvestAt = dllHarvestGuid = 0;
  dllHarvestTries = 0;
  dllHarvestRetry = false;
  dllHarvestCancelRetry = false;
  dllHarvestCastSeen = false;
  dllHarvestResult = HarvestIdle;
  dllHarvestGate.clear();
}
std::string harvestPoseDiag(const ClientState &state) {
  const Position node = gather.targetPosition();
  const float dist = gatherDistance3d(state.position, node);
  std::ostringstream out;
  out << " player_xyz=" << state.position.x << "," << state.position.y << ","
      << state.position.z << " node_xyz=" << node.x << "," << node.y << ","
      << node.z << " dist3d=" << dist;
  return out.str();
}
int currentFault() {
  if (foregroundFlight)
    return keyboard.fault();
  return backgroundMouse ? backgroundInput.fault() : wasdInput.fault();
}
void noteUiProgress() {
  lastUiProgress = GetTickCount();
  if (backgroundMouse || harvestBridgeStarted || backgroundInput.attached())
    backgroundInput.heartbeat();
}
void refreshHarvestHeartbeat() {
  if (gatherMode || backgroundMouse)
    noteUiProgress();
}
DWORD WINAPI keepaliveProc(LPVOID) {
  while (keepaliveRun.load()) {
    const uint32_t now = GetTickCount();
    if (bridgeKeepaliveShouldPulse(now, lastUiProgress.load(),
                                   movementActive.load(), uiModal.load()))
      backgroundInput.heartbeat();
    Sleep(40);
  }
  return 0;
}
void startKeepalive() {
  if (keepaliveThread)
    return;
  keepaliveRun = true;
  keepaliveThread = CreateThread(nullptr, 0, keepaliveProc, nullptr, 0, nullptr);
}
void stopKeepalive() {
  keepaliveRun = false;
  if (keepaliveThread) {
    WaitForSingleObject(keepaliveThread, 500);
    CloseHandle(keepaliveThread);
    keepaliveThread = nullptr;
  }
}
void refreshWasdHeartbeat() {
  if (backgroundWasd)
    wasdInput.heartbeat();
  refreshHarvestHeartbeat();
}
Position start = mapProfiles[0].sampleStart, goal = mapProfiles[0].sampleEnd;
fs::path appDir;
std::wstring attachStatus =
    L"Start WoW and log into your character, then select its PID and attach.";
std::wstring routeStatus = L"Draw or load a gather loop, then start gathering.";
std::vector<std::wstring> logLines;
double scale = 1.0, viewSpan = 190;
float centerX = -385, centerY = 2215, floorZ = 42;
int D(int x) { return static_cast<int>(x * scale + 0.5); }
std::wstring widen(const std::string &s) {
  if (s.empty())
    return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), s.size(), nullptr, 0);
  std::wstring r(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), s.size(), r.data(), n);
  return r;
}
std::string narrow(const std::wstring &s) {
  if (s.empty())
    return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), s.size(), nullptr, 0,
                              nullptr, nullptr);
  std::string r(n, 0);
  WideCharToMultiByte(CP_UTF8, 0, s.data(), s.size(), r.data(), n, nullptr,
                      nullptr);
  return r;
}
std::string escape(const std::string &s) {
  std::string r;
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') {
      r += '\\';
      r += c;
    } else if (c >= 32)
      r += c;
  }
  return r;
}
void log(const std::wstring &s) {
  if (logLines.size() > 100)
    logLines.erase(logLines.begin());
  logLines.push_back(s);
  if (mainWindow) {
    if (auto history = GetDlgItem(mainWindow, ui::ACTIVITY)) {
      std::wstring lines;
      for (const auto &entry : logLines)
        lines += entry + L"\r\n";
      SetWindowTextW(history, lines.c_str());
      SendMessageW(history, EM_SETSEL, lines.size(), lines.size());
      SendMessageW(history, EM_SCROLLCARET, 0, 0);
    }
  }
}
void logMotion(const char *event, const std::string &reason) {
  navigatorLog().write(event, reason);
}
void recordMovementTick(uint64_t now, const ClientState &state,
                        const char *phase, bool rightClick) {
  MovementTickSample sample;
  sample.t = now;
  sample.state = phase;
  sample.pos = state.position;
  sample.facing = state.facing;
  sample.waypoint = lastMotionCmd.waypoint;
  const bool groundApproach = gatherMode && flyingRoute && !state.flying &&
                              gather.phase()==GatherPhase::GoToNode;
  const bool flightTick = gatherMode && flyingRoute && !groundApproach;
  sample.aim = flightTick ? lastFlightCmd.aim : lastMotionCmd.aim;
  sample.headingError = flightTick ? lastFlightCmd.headingError
                                                    : lastMotionCmd.headingError;
  sample.forwardGate = lastMotionCmd.forwardGate;
  sample.unstickAttempts = lastMotionCmd.unstickAttempts;
  sample.stallMs = lastMotionCmd.stallMs;
  sample.stallDisp = lastMotionCmd.stallDisp;
  sample.replanCount = moveDiag.replans();
  sample.replanReason = lastMotionCmd.replanReason;
  sample.vmapHit = lastMotionCmd.vmapHit;
  if (gatherMode && flyingRoute && vmaps.lastHit().hit && sample.vmapHit.empty())
    sample.vmapHit = vmaps.lastHit().model.empty() ? "flight obstacle"
                                                   : vmaps.lastHit().model;
  sample.turnMethod = lastTurnMethod;
  sample.facingDelta = lastFacingDelta;
  sample.vmapJumpable = lastMotionCmd.vmapJumpable;
  if (vmaps.lastHit().hit) {
    sample.vmapDistance = vmaps.lastHit().distance;
    sample.vmapPoint = vmaps.lastHit().point;
  }
  sample.jump = lastMotionCmd.jump;
  sample.swimming = lastMotionCmd.swimming;
  sample.loopS = gatherMode ? gather.progress() : 0;
  sample.snapDist = lastSnapDist;
  sample.lateralOffset = lastMotionCmd.lateralOffset;
  sample.rightClick = rightClick;
  sample.mounted = state.mounted;
  sample.flying = state.flying;
  sample.canFly = state.canFly;
  sample.falling = state.falling;
  sample.pitch = state.pitch;
  sample.flightState = flightTick
                           ? flightSubStateName(lastFlightCmd.state)
                           : "";
  sample.spatialProbe = spatial::queryStateName(lastSpatialHit.state);
  sample.spatialSource = spatial::hitSourceName(lastSpatialHit.source);
  sample.terrainStatus = spatial::tileStatusName(world.groundAt(state.position.x,
                                                                state.position.y)
                                                     .tile);
  {
    auto ground = world.groundAt(state.position.x, state.position.y);
    if (ground.terrain.known)
      sample.terrainZ = ground.terrain.z;
  }
  sample.corridorCached = lastCorridor.cached;
  sample.planMs = activeFlightPlan.planningMs;
  sample.planExpanded = activeFlightPlan.expanded;
  sample.planDirect = activeFlightPlan.direct;
  if (lastSpatialHit.state == spatial::QueryState::Hit && sample.vmapHit.empty())
    sample.vmapHit = lastSpatialHit.model.empty()
                         ? spatial::hitSourceName(lastSpatialHit.source)
                         : lastSpatialHit.model;
  sample.dist3d = groundApproach ? gatherDistance3d(state.position,gather.targetPosition())
                                 : lastFlightCmd.dist3d;
  sample.ascend = flightTick && lastFlightCmd.ascend;
  sample.descend = flightTick && lastFlightCmd.descend;
  sample.casting = state.castingSpellId != 0;
  sample.channeling = state.channelSpellId != 0;
  sample.lootOpen = state.lootOpen;
  sample.sawCast = gatherMode && gather.sawCast();
  sample.targetPresent = false;
  if (gatherMode && gather.targetGuid()) {
    auto scan = nearbyHistory.live(now, state);
    if (scan) {
      for (const auto &o : scan->objects) {
        if (o.guid == gather.targetGuid()) {
          sample.targetPresent = true;
          break;
        }
      }
    }
  }
  if (backgroundWasd) {
    sample.w = wasdInput.wHeld();
    sample.a = wasdInput.aHeld();
    sample.d = wasdInput.dHeld();
  } else {
    sample.w = foregroundFlight ? keyboard.forwardRequested() : backgroundMouse ? backgroundInput.forwardRequested() : lastMotionCmd.forward;
  }
  sample = moveDiag.tick(sample);
  std::ostringstream line;
  line << "dt=" << sample.dt << " state=" << sample.state << " xyz="
       << sample.pos.x << "," << sample.pos.y << "," << sample.pos.z
       << " face=" << sample.facing << " wp=" << sample.waypoint
       << " err=" << sample.headingError << " W=" << sample.w
       << " A=" << sample.a << " D=" << sample.d
       << " gate=" << sample.forwardGate << " turn=" << sample.turnMethod
       << " dface=" << sample.facingDelta
       << " stall=" << sample.stallMs << "/" << sample.stallDisp
       << " swim=" << (sample.swimming ? 1 : 0) << " speed=" << sample.speed
       << " loop_s=" << sample.loopS << " snap=" << sample.snapDist
       << " mounted=" << (sample.mounted ? 1 : 0)
       << " casting=" << (sample.casting ? 1 : 0)
       << " channeling=" << (sample.channeling ? 1 : 0)
       << " loot_open=" << (sample.lootOpen ? 1 : 0)
       << " target_present=" << (sample.targetPresent ? 1 : 0)
       << " saw_cast=" << (sample.sawCast ? 1 : 0)
       << " flying=" << (sample.flying ? 1 : 0)
       << " pitch=" << sample.pitch
       << " flight=" << sample.flightState
       << " dist3d=" << sample.dist3d;
  navigatorLog().write("tick", line.str());
}
bool recovering();
#include "dark_controls.h"

HWND child(const wchar_t *type, const wchar_t *text, int id, DWORD style = 0) {
  const bool combo = !wcscmp(type,L"COMBOBOX");
  if (combo) style |= CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
  if (id == INTERACT_KEY || id == MOUNT_KEY) style |= ES_CENTER;
  HWND h = CreateWindowExW(0,
                           type, text,
                           WS_CHILD | WS_CLIPSIBLINGS | style, 0, 0,
                           1, 1, mainWindow,
                           reinterpret_cast<HMENU>(static_cast<intptr_t>(id)),
                           GetModuleHandleW(nullptr), nullptr);
  SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
  if (combo || !wcscmp(type,L"BUTTON") || !wcscmp(type,L"STATIC")) {
    SetPropW(h,L"NavigatorProc",reinterpret_cast<HANDLE>(GetWindowLongPtrW(h,GWLP_WNDPROC)));
    SetWindowLongPtrW(h,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(darkProc));
  }
  return h;
}
void place(int id, int x, int y, int w, int h) {
  MoveWindow(GetDlgItem(mainWindow, id), D(x), D(y), D(w), D(h), TRUE);
}
int selectedClient() {
  return static_cast<int>(SendMessageW(roster, LB_GETCURSEL, 0, 0));
}
void nearbyTick() {
  int selected = selectedClient();
  DWORD pid = selected >= 0 && selected < static_cast<int>(clients.size())
                  ? clients[selected]->pid
                  : 0;
  if (pid != nearbyPid) {
    nearbyHistory.clear();
    flameTrails.clear();
    nearbyPid = pid;
    nearbyRequestAt = 0;
  }
  for (auto &c : clients) {
    NearbySnapshot snapshot;
    if (c->collectNearby(snapshot) && c->pid == pid && c->state.valid &&
        snapshot.playerGuid == c->state.guid) {
      nearbyHistory.add(snapshot);
      flameTrails.add(snapshot);
      if (dpsMode && !snapshot.valid)
        dpsHistoryGate.reset(GetTickCount64());
    }
    if (c->pid == pid) {
      if (!c->state.valid) {
        nearbyHistory.clear();
        flameTrails.clear();
      }
      if (GetTickCount64() >= nearbyRequestAt) {
        c->requestNearby();
        nearbyRequestAt = GetTickCount64() + ((dpsMode || gatherMode) ? 50 : 200);
      }
    }
  }
  flameTrails.prune(GetTickCount64());
  if (!IsIconic(mainWindow) && GetTickCount64() >= nearbyPaintAt) {
    InvalidateRect(canvas, nullptr, FALSE);
    nearbyPaintAt = GetTickCount64() + 200;
  }
}
void publishIngamePath() {
  if (!backgroundInput.attached())
    return;
  PathRoutePoint points[kPathRouteMaxPoints];
  int count = 0;
  auto add = [&](Position p, uint32_t kind) {
    if (count >= kPathRouteMaxPoints)
      return;
    points[count++] = {p.x, p.y, p.z, kind};
  };
  if (moving && route.points.size() >= 2) {
    for (const auto &p : route.points)
      add(p, PathRouteActive);
  }
  if (gatherMode && flyingRoute && activeFlightPlan.valid) {
    for (const auto &p : activeFlightPlan.points)
      add(p, PathRouteActive);
  }
  if (gatherMode && routedPatrol.routed.closed()) {
    for (const auto &p : routedPatrol.routed.points())
      add(p, PathRouteLoop);
  }
  if (gatherMode && gather.targetGuid()) {
    add(gatherGoal, PathRouteNode);
  }
  backgroundInput.publishPath(ingamePathEnabled, points, count);
}
void overlayTick() {
  publishIngamePath();
  const bool ingameLive = ingamePathEnabled && backgroundInput.pathHookActive();
  if (ingameLive) {
    gameOverlay.hide("In-game path active.");
    return;
  }
  const bool overlayFallback =
      overlayEnabled || (ingamePathEnabled && backgroundInput.attached() &&
                         !backgroundInput.pathHookActive());
  if (!overlayFallback) {
    gameOverlay.hide("Overlay off.");
    return;
  }
  int i = selectedClient();
  if (i < 0 || i >= static_cast<int>(clients.size())) {
    gameOverlay.hide("Attach and select a client for the overlay.");
    return;
  }
  auto &client = *clients[i];
  uint64_t now = GetTickCount64();
  if (now >= overlayPollAt) {
    client.poll();
    overlayPollAt = now + 100;
  }
  auto camera = overlay::readCamera(
      [&](uint32_t a, void *b, size_t n) { return client.read(a, b, n); },
      client.base);
  const NearbySnapshot *snapshot =
      client.pid == nearbyPid ? nearbyHistory.live(now, client.state) : nullptr;
  std::vector<Position> path;
  if (moving && client.pid == movementPid && client.state.valid) {
    if (dpsMode && !dpsPlan.points.empty()) {
      path.push_back(client.state.position);
      for (size_t j = dpsWaypoint; j < dpsPlan.points.size(); ++j)
        path.push_back(dpsPlan.points[j]);
    } else if (!dpsMode && route.complete)
      path = route.points;
  }
  auto trails = snapshot ? flameTrails.visible(now, trailHistoryMs)
                         : std::vector<FlameTrailSegment>{};
  gameOverlay.render(
      gameOverlay.findWindow(client.pid), camera, client.state, snapshot,
      trails, now, trailHistoryMs, overlayRange, showNpcs, path,
      moving && client.pid == movementPid ? movementStatus
                                          : L"Visuals only | movement idle");
}
void fillCoordinates() {
  fillingCoordinates = true;
  float v[] = {start.x, start.y, start.z, goal.x, goal.y, goal.z};
  for (int i = 0; i < 6; ++i) {
    wchar_t b[40];
    swprintf(b, 40, L"%.3f", v[i]);
    SetWindowTextW(edits[i], b);
  }
  fillingCoordinates = false;
}
bool readCoordinates() {
  float v[6];
  for (int i = 0; i < 6; ++i) {
    wchar_t b[128];
    GetWindowTextW(edits[i], b, 128);
    wchar_t *end = nullptr;
    double x = wcstod(b, &end);
    while (end && iswspace(*end))
      ++end;
    if (end == b || !end || *end || !std::isfinite(x) || std::abs(x) > 50000) {
      routeStatus = L"Enter six valid world-coordinate numbers (X, Y, Z).";
      return false;
    }
    v[i] = static_cast<float>(x);
  }
  start = {v[0], v[1], v[2]};
  goal = {v[3], v[4], v[5]};
  return true;
}
void frameRoute() {
  centerX = (start.x + goal.x) * .5f;
  centerY = (start.y + goal.y) * .5f;
  floorZ = start.z;
  viewSpan =
      std::max(100.0, static_cast<double>(std::max(std::abs(start.x - goal.x),
                                                   std::abs(start.y - goal.y)) +
                                          90));
}
void showRouteStatus() {
  SetWindowTextW(routeLabel, routeStatus.c_str());
  InvalidateRect(canvas, nullptr, FALSE);
}
void movementControls();
CorpseRun recovery;
bool recovering() { return recovery.active; }
recovery_policy::FocusPause focusPause;
std::string previousMovement;
fs::path checkpointPath(){
  return appDir/L"logs"/("recovery-"+std::to_string(movementPid)+".txt");
}
void resetGatherDiagnostics(){
  if(moveDiag.hasMovement() && (previousMovement.empty() || moveDiag.durationMs()>=30000)){
    std::ostringstream saved;
    moveDiag.writeRun(saved,kNavigatorVersion,ICC_NAVIGATOR_GIT_SHA);
    previousMovement=saved.str();
  }
  moveDiag.reset(movementModeName(),GetTickCount64());
}
Position corpse{};
int deathMap = -1;
std::vector<Position> spiritPath;
size_t spiritIndex = 0;
uint64_t nextPlan = 0, lastProgress = 0;
Position progressMark{};
unsigned spiritRetry = 0;
float bestSpiritDistance=1e9f;
bool spiritExit = false;
int lastRecoverResult = RecoverIdle;
int lastRecoverCmd = RecoverNone;
void stopMovement(const std::wstring &reason) {
  const bool saveRun=moving && gatherMode && moveDiag.hasMovement();
  focusPause={};
  defenseTrace().record(GetTickCount64(),"stop_begin",narrow(reason));
  defense.reset(); heldForHeal=false; pendingKey=0;
  recovery = {};
  spiritPath.clear();
  lastRecoverResult = RecoverIdle;
  lastRecoverCmd = RecoverNone;
  keyboard.stop();
  bool backgroundStopped = backgroundInput.stop();
  bool wasdStopped = wasdInput.stop();
  gatherPostSteer = false;
  wasdSteering.stop();
  if (backgroundMouse || harvestBridgeStarted)
    log(backgroundInput.diagnostics());
  harvestBridgeStarted = false;
  harvestAttachAt = 0;
  harvestAttachFails = 0;
  clearDllHarvestState();
  harvestStop.reset();
  harvestStopSampleAt = 0;
  lastCompletedHarvests = 0;
  if (backgroundWasd)
    log(wasdInput.diagnostics());
  if (armed || moving) {
    lastSmooth = smoothMode();
    lastForeground = foregroundFlight;
  }
  movementActive = false;
  foregroundFlight = false;
  backgroundMouse = false;
  backgroundWasd = true;
  follower.stop();
  motion.stop();
  gather.stop();
  forwardGuard.reset();
  outdoorGround.reset();
  outdoorUnstick.reset();
  armed = moving = dpsMode = gatherMode = false;
  gatherHasGoal = false;
  movementStatus = reason;
  if (!backgroundStopped)
    movementStatus = L"Native input release is still pending. Stop manually "
                     L"or close that WoW client; export diagnostics.";
  if (!wasdStopped)
    movementStatus = L"Background WASD key release is still pending. Close "
                     L"that WoW client if a key remains held.";
  SetWindowTextW(movementLabel, movementStatus.c_str());
  log(movementStatus);
  logMotion("stop", narrow(reason));
  moveDiag.event(GetTickCount64(), "stop", narrow(reason));
  defenseTrace().record(GetTickCount64(),"cleanup",narrow(movementStatus));
  moveDiag.noteStop(narrow(reason));
  if(saveRun && moveDiag.durationMs()>=30000){
    std::ofstream out(appDir/L"logs"/L"last-gather-run.json");
    moveDiag.writeRun(out,kNavigatorVersion,ICC_NAVIGATOR_GIT_SHA);
    out.close();
    if(!out) log(L"Could not save last-gather-run.json.");
  }
  unreachableSince = 0;
  lastGatherPhase = GatherPhase::Idle;
  movementControls();
}
void refreshMobThreats(uint64_t now);
bool maybeReplanForMobs(WowClient &client, Position dest, uint64_t now);
void plan() {
  route = {};
  if (readCoordinates()) {
    nav.resetCorridorKeep();
    nav.prepare(start, 900.f);
    nav.prepare(goal, 900.f);
    nav.prepareCorridor(start, goal);
    if (nav.outdoor()) {
      Position snapped;
      if (nav.snapDestination(goal.x, goal.y, goal.z, snapped))
        goal = snapped;
    }
    refreshMobThreats(GetTickCount64());
    route = nav.route(start, goal);
    moveDiag.route(GetTickCount64(), "plan", route);
    navigatorLog().write("route", route.message);
    frameRoute();
    std::wostringstream s;
    s << widen(route.message);
    if (route.complete)
      s << L"\r\n"
        << route.points.size() << L" waypoints  |  " << std::fixed
        << std::setprecision(1) << route.distance << L" yards  |  snap "
        << route.startSnap << L" / " << route.endSnap << L" yd";
    routeStatus = s.str();
  }
  log(routeStatus);
  showRouteStatus();
}
void sampleRoute() {
  start = mapProfiles[selectedMap].sampleStart;
  goal = mapProfiles[selectedMap].sampleEnd;
  capturedStart = capturedEnd = false;
  fillCoordinates();
  plan();
}
std::filesystem::path currentMapDirectory() {
  auto resolved = resolveMapDirectory(appDir, mapProfiles[selectedMap].id);
  if (!resolved.empty())
    return resolved;
  return appDir / L"data" / L"mmaps";
}
void prepareVisibleMesh() {
  if (!nav.mesh())
    return;
  nav.prepare({centerX, centerY, floorZ}, float(std::max(viewSpan, 180.0)));
}
// The live overlay changes several times a second. Keep the expensive map
// raster independent of movement data and of the navigation tile cache.
struct CanvasBuffer {
  HDC dc = nullptr;
  HBITMAP bitmap = nullptr;
  HGDIOBJ original = nullptr;
  LONG width = 0, height = 0;

  void clear() {
    if (original) SelectObject(dc, original);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    original = bitmap = nullptr;
    dc = nullptr;
    width = height = 0;
  }
  bool ensure(HDC screen, RECT r) {
    if (dc && width == r.right && height == r.bottom) return true;
    clear();
    dc = CreateCompatibleDC(screen);
    bitmap = CreateCompatibleBitmap(screen, r.right, r.bottom);
    if (!dc || !bitmap || !(original = SelectObject(dc, bitmap))) {
      clear();
      return false;
    }
    width = r.right;
    height = r.bottom;
    return true;
  }
};
CanvasBuffer mapBase, mapFrame;
using ViewKey = std::tuple<LONG,LONG,int,float,float,float,double,bool,
                           WorldMapMode,const WorldMapLayer *>;
ViewKey cachedView{};
void loadWorldMaps() {
  cachedView = {};
  static bool defaultsApplied = false;
  worldMapBitmaps.clear();
  loadWorldMapCatalog(appDir, worldMaps);
  if (!defaultsApplied) {
    showNavmesh = !worldMaps.loaded;
    defaultsApplied = true;
  }
  if (worldMapCombo) {
    EnableWindow(worldMapCombo, worldMaps.loaded ? TRUE : FALSE);
    SendMessageW(worldMapCombo, CB_SETCURSEL,
                 worldMaps.loaded ? int(worldMapMode) : int(WorldMapMode::Off),
                 0);
  }
  HWND meshBox = GetDlgItem(mainWindow, SHOW_NAVMESH);
  if (meshBox)
    SendMessageW(meshBox, BM_SETCHECK, showNavmesh ? BST_CHECKED : BST_UNCHECKED,
                 0);
}
void invalidateFlightPlan() {
  partialHoldUntil = 0;
  previousCruiseAt = 0;
  corridorProgress = {};
  flightPlanner.cancel();
  activeFlightPlan = {};
  flightPlanRequested = false;
  lastFlightPlanAt = 0;
  lastCorridor = {};
}

void loadMap() {
  flightPlanner.stop();
  invalidateFlightPlan();
  route = {};
  capturedStart = capturedEnd = false;
  loadWorldMaps();
  if (!worldMaps.loaded) log(widen(worldMaps.status));
  std::string error;
  const int mapId = mapProfiles[selectedMap].id;
  auto directory = currentMapDirectory();
  auto fallback = fallbackMapDirectory(appDir, mapId, directory);
  if (nav.load(directory, error, mapId, fallback)) {
    nav.prepare(mapProfiles[selectedMap].sampleStart, 900.f);
    std::string vmapError;
    auto vmapDir = appDir / L"data" / L"vmaps";
    if (!std::filesystem::exists(vmapDir))
      vmapDir = appDir / L"vmaps";
    if (vmaps.load(vmapDir, mapId, vmapError)) {
      nav.setVmaps(&vmaps);
      vmaps.prepare(mapProfiles[selectedMap].sampleStart);
    } else {
      nav.setVmaps(nullptr);
      log(widen(vmaps.status()));
    }
    auto mapsDir = appDir / L"data" / L"maps";
    if (!std::filesystem::exists(mapsDir))
      mapsDir = appDir / L"maps";
    terrain.configure(mapsDir, mapId);
    world.bind(&terrain, vmaps.loaded() ? &vmaps : nullptr, mapId);
    // VMap preparation mutates the tile cache. Only Terrain supports sharing.
    const bool modelsReady = vmaps.loaded() &&
                             plannerModels.load(vmapDir, mapId, vmapError);
    plannerWorld.bind(&terrain, modelsReady ? &plannerModels : nullptr, mapId);
    flightPlanner.bind(&world, &plannerWorld);
    flightPlanner.startWorker();
    flightPlanner.reset();
    activeFlightPlan = {};
    motion.setTerrainClear([](Position a, Position b) {
      return world.groundSegmentClear(a, b);
    });
    if (terrain.enabled()) {
      world.ensure(mapProfiles[selectedMap].sampleStart, 400);
      log(L"Terrain maps ready");
    } else {
      log(L"Terrain maps missing: cliffs and holes use navmesh height only");
    }
    std::wstring message =
        widen(loadedMapName(mapId, nav.indexedTileCount())) + L"  |  " +
        std::to_wstring(nav.tileCount()) + L"/" +
        std::to_wstring(nav.indexedTileCount()) + L" tiles  |  " +
        directory.filename().wstring();
    if (!nav.datasetNote().empty())
      message += L"  |  " + widen(nav.datasetNote());
    if (!vmaps.loaded())
      message += L"  |  VMaps missing: fences/doodads not detected";
    else
      message += L"  |  VMaps ready";
    if (!terrain.enabled())
      message += L"  |  Terrain maps missing";
    else
      message += L"  |  Terrain maps ready";
    SetWindowTextW(meshLabel, message.c_str());
    log(message);
    sampleRoute();
  } else {
    SetWindowTextW(meshLabel, L"Map data unavailable. Run NavigatorSetup.exe to prepare this area.");
    start = mapProfiles[selectedMap].sampleStart;
    goal = mapProfiles[selectedMap].sampleEnd;
    fillCoordinates();
    frameRoute();
    log(widen(error));
    routeStatus = L"Map unavailable. Run NavigatorSetup.exe or select another area.";
    showRouteStatus();
  }
}
void refresh() {
  choices = findWowProcesses();
  SendMessageW(processCombo, CB_RESETCONTENT, 0, 0);
  for (auto &c : choices)
    SendMessageW(processCombo, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(c.label.c_str()));
  EnableWindow(GetDlgItem(mainWindow, ATTACH), !choices.empty());
  if (!choices.empty()) {
    SendMessageW(processCombo, CB_SETCURSEL, 0, 0);
    attachStatus = L"Select your client and click Attach.";
    SetWindowTextW(statusLabel, attachStatus.c_str());
  } else {
    attachStatus =
        L"Start WoW 3.3.5a, then click Refresh.";
    SetWindowTextW(statusLabel, attachStatus.c_str());
  }
}
void updateRoster() {
  int sel = selectedClient();
  const bool redraw=IsWindowVisible(roster);
  if (redraw) SendMessageW(roster, WM_SETREDRAW, FALSE, 0);
  SendMessageW(roster, LB_RESETCONTENT, 0, 0);
  for (auto &c : clients) {
    std::wostringstream s;
    s << L"PID " << c->pid << L"  |  " << c->name;
    if (c->state.valid)
      s << L"  |  " << c->state.health << L"/" << c->state.maxHealth
        << L" HP  |  " << std::fixed << std::setprecision(1)
        << c->state.position.x << L", " << c->state.position.y << L", "
        << c->state.position.z;
    else
      s << L"  |  " << widen(c->state.message);
    SendMessageW(roster, LB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(s.str().c_str()));
  }
  if (sel >= 0 && sel < static_cast<int>(clients.size()))
    SendMessageW(roster, LB_SETCURSEL, sel, 0);
  else if (!clients.empty())
    SendMessageW(roster, LB_SETCURSEL, 0, 0);
  if (redraw) SendMessageW(roster, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(roster, nullptr, TRUE);
  movementControls();
}
void movementControls() {
  bool active = armed || moving;
  int i = selectedClient();
  for (int id :
       {MAP_SELECT, PROCESSES, REFRESH, EXPORT,
        ROSTER, TRAIL_HISTORY, 300, 301, 302, 303, 304, 305,
        LOOP_DRAW, LOOP_CLEAR, LOOP_SAVE, LOOP_LOAD,
        LEVEL_FLIGHT_Z, SAVE_LEVELED,
        INTERACT_KEY, MOUNT_KEY, SMOOTH_FLIGHT, TOGGLE_HERBS, TOGGLE_MINING,
        TOGGLE_CHESTS, TOGGLE_SKIN, DLL_HARVEST, REVIVE})
    EnableWindow(GetDlgItem(mainWindow, id), !active);
  EnableWindow(GetDlgItem(mainWindow, ATTACH), !active && !choices.empty());
  EnableWindow(GetDlgItem(mainWindow, DETACH), !active && i>=0);
  EnableWindow(GetDlgItem(mainWindow, GATHER),
               i>=0 && i<int(clients.size()) && clients[i]->state.valid &&
                   !active && hotkeyReady && movementWorkerReady() &&
                   patrol.closed() && outdoorMapId(mapProfiles[selectedMap].id));
  EnableWindow(GetDlgItem(mainWindow, STOP), active);
  EnableWindow(GetDlgItem(mainWindow, GATHER_STOP), active);
}
WowClient *movementClient() {
  for (auto &c : clients)
    if (c->pid == movementPid)
      return c.get();
  return nullptr;
}
bool routeUsable(const RouteResult &r) {
  return r.complete || (r.partial && r.points.size() >= 2);
}
bool applyLiveRoute(WowClient &client, Position dest, uint64_t now,
                    bool replaceActive) {
  if (!liveReroute.replanReady(now) && motion.active())
    return true;
  refreshWasdHeartbeat();
  Position real = client.state.position;
  Position from = real;
  float snapDist = 0.f;
  lastSnapDist = 0.f;
  nav.prepare(from, 900.f);
  nav.prepare(dest, 900.f);
  if (outdoorLiveReroute()) {
    Position safe{};
    if (nav.snapDestination(from.x, from.y, from.z, safe)) {
      snapDist = std::hypot(safe.x - real.x, safe.y - real.y);
      lastSnapDist = snapDist;
      const float snapZ = std::fabs(safe.z - real.z);
      if (!nav.onGround(real) || snapDist > 1.0f || snapZ > 1.0f)
        from = safe;
    }
  }
  nav.prepareCorridor(from, dest);
  refreshMobThreats(now);
  refreshWasdHeartbeat();
  auto next = nav.route(from, dest);
  if (!routeUsable(next) && outdoorLiveReroute()) {
    nav.prepareCorridor(from, dest, 1600.f);
    next = nav.route(from, dest);
  }
  refreshWasdHeartbeat();
  moveDiag.route(now, "replan", next);
  const uint64_t replanAgeMs = motion.lastReplanAge(now);
  if (gatherMode && gather.phase() == GatherPhase::GoToNode &&
      routeUsable(next) &&
      !gatherDetourAcceptable(next.straightDistance, next.distance)) {
    logMotion("replan-fail", "node replan detour rejected");
    moveDiag.event(now, "replan",
                   "rejected node replan with excessive detour");
    if (motion.active())
      return true;
    gather.abandonAndAdvance(
        now, "Node route detours too far; rejoining the loop.");
    gatherHasGoal = false;
    motion.stop();
    return false;
  }
  if (!routeUsable(next)) {
    logMotion("replan-fail", next.message);
    moveDiag.event(now, "replan", std::string("failed: ") + next.message);
    liveReroute.noteFailure();
    if (!unreachableSince)
      unreachableSince = now;
    if (now - unreachableSince < 45000)
      return false;
    if (gatherMode) {
      liveReroute.reset(now, client.state.position);
      gather.abandonAndAdvance(
          now, "Unreachable gather goal; advancing the patrol loop.");
      gatherHasGoal = false;
      motion.stop();
      unreachableSince = 0;
      return false;
    }
    stopMovement(L"Stopped: destination stayed unreachable for 45 seconds.");
    return false;
  }
  liveReroute.noteSuccess(client.state.position, now);
  unreachableSince = 0;
  const bool prependSnap =
      snapDist > 1.0f || std::fabs(from.z - real.z) > 1.0f;
  if (prependSnap &&
      (next.points.empty() ||
       std::hypot(next.points.front().x - real.x,
                  next.points.front().y - real.y) > 0.4f))
    next.points.insert(next.points.begin(), real);
  const std::string replanNote =
      next.message + " snap_dist=" + std::to_string(snapDist) +
      " lateral=" + std::to_string(motion.lastLateral()) +
      " since_replan_ms=" + std::to_string(replanAgeMs);
  logMotion("replan", replanNote);
  moveDiag.event(now, "replan", replanNote);
  route = std::move(next);
  start = client.state.position;
  if (replaceActive && motion.active())
    motion.replace(route.points, client.state, now);
  else
    motion.begin(route.points, client.state, now);
  motion.setOutdoor(outdoorLiveReroute());
  motion.setKeyboardTurns(backgroundWasd);
  motion.setSnapLeg(prependSnap);
  motion.setStartSnap(snapDist);
  forwardGuard.reset();
  return true;
}
bool driveMotion(WowClient &client, Position dest, uint64_t now, bool &forward,
                 float &headingError, int &turn, std::wstring &stopReason) {
  auto cmd = motion.step(client.state, now, &nav, &vmaps);
  lastMotionCmd = cmd;
  if (cmd.replan && outdoorLiveReroute()) {
    if (!motion.allowReplan(now, cmd.replanReason)) {
      cmd.replan = false;
      if (!cmd.aimSet && !route.points.empty()) {
        cmd.aim = route.points[std::min(motion.waypoint(), route.points.size() - 1)];
        cmd.aimSet = true;
      }
      cmd.headingError = RouteFollower::angle(
          std::atan2(cmd.aim.y - client.state.position.y,
                     cmd.aim.x - client.state.position.x) -
          client.state.facing);
      cmd.turn = std::abs(cmd.headingError) > 0.04f
                     ? (cmd.headingError > 0 ? 1 : -1)
                     : 0;
      cmd.forward = !cmd.corridorBlocked && cmd.aimSet &&
                    std::abs(cmd.headingError) < 1.2f;
      if (!cmd.corridorBlocked)
        cmd.forwardGate = "replan throttled; following current route";
    } else if (!applyLiveRoute(client, dest, now, true) && !moving) {
      return false;
    } else {
      cmd = motion.step(client.state, now, &nav, &vmaps);
    }
  }
  if (!cmd.stopReason.empty()) {
    if (outdoorLiveReroute() && applyLiveRoute(client, dest, now, false))
      cmd = motion.step(client.state, now, &nav, &vmaps);
    else {
      stopReason = widen(cmd.stopReason);
      return false;
    }
  }
  if (!cmd.stopReason.empty()) {
    stopReason = widen(cmd.stopReason);
    return false;
  }
  if (cmd.arrived) {
    forward = false;
    headingError = 0;
    turn = 0;
    stopReason = L"arrived";
    return true;
  }
  forward = cmd.forward;
  headingError = cmd.headingError;
  turn = cmd.turn;
  if (cmd.jump) {
    pulseJump();
    std::ostringstream jump;
    jump << (cmd.jumpReason.empty() ? "stall jump" : cmd.jumpReason)
         << " stall_ms=" << cmd.stallMs << " disp=" << cmd.stallDisp
         << " heading=" << cmd.headingError
         << " attempts=" << cmd.unstickAttempts;
    logMotion("jump", jump.str());
    moveDiag.event(now, "jump", jump.str());
  }
  if (!cmd.replanReason.empty())
    moveDiag.event(now, "replan", cmd.replanReason);
  lastMotionCmd = cmd;
  return true;
}
void startMovement() {
  int i = selectedClient();
  if (armed || moving || !hotkeyReady || !movementWorkerReady() ||
      !capturedEnd || i < 0 || i >= static_cast<int>(clients.size()))
    return;
  auto &client = *clients[i];
  client.poll();
  if (!client.state.valid || !client.state.health || !readCoordinates()) {
    stopMovement(
        L"Cannot start: check live character readings and coordinates.");
    return;
  }
  start = client.state.position;
  fillCoordinates();
  plan();
  const float limit =
      movementDistanceLimit(mapProfiles[selectedMap].id, nav.indexedTileCount());
  if (!route.complete || route.distance > limit) {
    stopMovement(L"Need a complete route of " +
                 std::to_wstring(int(limit)) +
                 L" yards or less for this movement.");
    return;
  }
  movementPid = client.pid;
  movementGuid = client.state.guid;
  countdownUntil = GetTickCount64() + 5000;
  armed = true;
  movementControls();
  movementStatus =
      backgroundWasd
          ? L"Background WASD starts in 5 seconds. WoW may stay unfocused. "
            L"No CTM or DLL. F8 stops."
          : backgroundMouse
                ? L"Background native W + mouse test starts in 5 seconds. Leave "
                  L"Navigator "
                  L"in front; keep mouse still during the turn check. F8 stops."
                : L"Starting in 5 seconds. Switch to the selected WoW window. "
                  L"Close chat; release keys. F8 cancels.";
  SetWindowTextW(movementLabel, movementStatus.c_str());
  log(movementStatus);
}
int readKeyVk(int id, int fallback) {
  wchar_t text[8]{};
  GetWindowTextW(GetDlgItem(mainWindow, id), text, 8);
  for (wchar_t *p = text; *p; ++p) {
    if (*p == L' ' || *p == L'\t')
      continue;
    wchar_t c = towupper(*p);
    if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9'))
      return int(c);
    break;
  }
  return fallback;
}
int readInteractVk() { return readKeyVk(INTERACT_KEY, 'G'); }
int readMountVk() { return readKeyVk(MOUNT_KEY, 0); }
void applyGatherToggles() {
  GatherFilter filter;
  filter.herbs = SendMessageW(GetDlgItem(mainWindow, TOGGLE_HERBS), BM_GETCHECK, 0,
                              0) == BST_CHECKED;
  filter.mining = SendMessageW(GetDlgItem(mainWindow, TOGGLE_MINING), BM_GETCHECK,
                               0, 0) == BST_CHECKED;
  filter.chests = SendMessageW(GetDlgItem(mainWindow, TOGGLE_CHESTS), BM_GETCHECK,
                               0, 0) == BST_CHECKED;
  filter.skinning = SendMessageW(GetDlgItem(mainWindow, TOGGLE_SKIN), BM_GETCHECK,
                                 0, 0) == BST_CHECKED;
  gather.setFilter(filter);
}
void refreshMobThreats(uint64_t now) {
  if (now < mobRefreshAt)
    return;
  mobRefreshAt = now + 1500;
  mobThreats.clear();
  int i = selectedClient();
  if (i >= 0 && i < static_cast<int>(clients.size()) &&
      clients[i]->state.valid) {
    const NearbySnapshot *scan =
        clients[i]->pid == nearbyPid
            ? nearbyHistory.live(now, clients[i]->state)
            : nullptr;
    if (scan)
      mobThreats = collectMobThreats(*scan, int(clients[i]->state.level),
                                     clients[i]->state.guid);
  }
  nav.setMobThreats(mobThreats, avoidMobs);
}
bool maybeReplanForMobs(WowClient &client, Position dest, uint64_t now) {
  if (!avoidMobs || mobThreats.empty() || route.points.size() < 2)
    return false;
  if (lastMobReplanAt && now - lastMobReplanAt < 3000)
    return false;
  if (countMobHits(route.points, mobThreats) == 0)
    return false;
  lastMobReplanAt = now;
  navigatorLog().write("mobs", "mob entered the path; replanning");
  return applyLiveRoute(client, dest, now, true);
}
void snapPatrolToMesh() {
  if (flyingRoute || !nav.mesh())
    return;
  std::vector<Position> snapped;
  for (auto p : patrol.points()) {
    Position hit = p;
    nav.prepare(p, 400.f);
    float preferZ = p.z;
    int i = selectedClient();
    if (i >= 0 && i < static_cast<int>(clients.size()) &&
        clients[i]->state.valid)
      preferZ = clients[i]->state.position.z;
    nav.pick(p.x, p.y, preferZ, hit);
    snapped.push_back(hit);
  }
  patrol.setPoints(std::move(snapped));
  gather.setLoop(patrol);
}
float flyingObstacleFloor(Position point) {
  world.ensure(point, 250);
  const float cruise = world.cruiseAltitude(point.x, point.y, point.z);
  if (cruise > -1e8f)
    return cruise;
  // Without an ADT surface a mesh pick could be the lakebed.
  if (!world.groundAt(point.x, point.y).terrain.known)
    return point.z;
  float floor = point.z;
  nav.prepare(point, 250.f);
  Position ground{};
  if (nav.pick(point.x, point.y, point.z + 60.f, ground) ||
      nav.pick(point.x, point.y, point.z, ground))
    floor = std::max(floor, ground.z + kFlightCruiseClearYards);
  return floor;
}
bool flyingSegmentBlocked(Position a, Position b) {
  return !world.cruiseSegmentClear(a, b);
}
bool applyFlyingProfile(const GathererProfile &profile, std::wstring &status) {
  rawFlyingProfile = profile;
  GathererProfile use = profile;
  std::string summary;
  if (levelFlightZ && profile.flying) {
    FlightFloorFn floor;
    if (nav.mesh() || vmaps.loaded() || terrain.enabled())
      floor = flyingObstacleFloor;
    FlightChordFn clear;
    if (terrain.enabled() || vmaps.loaded())
      clear = [](Position a, Position b) {
        return world.segmentClear(a,b) && spatial::flightWorldClear(world,a,b);
      };
    auto leveled = levelFlyingRoute(profile, floor, clear);
    use = leveled.profile;
    if (terrain.enabled() || vmaps.loaded()) {
      use = reshapeFlyingRoute(use, flyingSegmentBlocked);
      use = spatial::reshapeFlyingRoutePlanner(use, flightPlanner.planner(),
                                               flightPlanner.grid());
    }
    if (floor) {
      auto finalRoute = levelFlyingRoute(use, floor, clear);
      finalRoute.stats.originalTravel = leveled.stats.originalTravel;
      finalRoute.stats.originalReversals = leveled.stats.originalReversals;
      summary = flightLevelSummary(finalRoute.stats);
      use = std::move(finalRoute.profile);
    } else {
      summary = leveled.summary;
    }
    log(widen("Leveled flight Z: " + summary));
    navigatorLog().write("flight", "leveled " + summary);
  }
  if (!applyGathererProfile(use, patrol))
    return false;
  flyingRoute = profile.flying;
  gather.setFlyingRoute(flyingRoute);
  gather.setLoop(patrol);
  status = flyingRoute
               ? (levelFlightZ ? L"Flying route loaded and Z leveled. "
                               : L"Flying GathererProfile loaded. ")
               : L"Patrol loop loaded.";
  if (!summary.empty())
    status += widen(summary);
  else if (flyingRoute)
    status += L"Set a flying mount key, then Start gathering.";
  return true;
}
void framePatrol() {
  if (patrol.points().empty())
    return;
  float minX = patrol.points()[0].x, maxX = minX, minY = patrol.points()[0].y,
        maxY = minY;
  for (auto p : patrol.points()) {
    minX = std::min(minX, p.x);
    maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y);
    maxY = std::max(maxY, p.y);
  }
  centerX = (minX + maxX) * 0.5f;
  centerY = (minY + maxY) * 0.5f;
  floorZ = patrol.points()[0].z;
  viewSpan = std::max(120.0, double(std::max(maxX - minX, maxY - minY) + 80));
  prepareVisibleMesh();
  InvalidateRect(canvas, nullptr, FALSE);
}
void startGather() {
  int i = selectedClient();
  if (armed || moving || !hotkeyReady || !movementWorkerReady() || i < 0 ||
      i >= int(clients.size()))
    return;
  auto &client = *clients[i];
  client.poll();
  if (client.state.mapIdValid) {
    int idx = mapProfileIndex(client.state.mapId);
    if (idx >= 0 && idx != selectedMap) {
      selectedMap = idx;
      SendMessageW(mapCombo, CB_SETCURSEL, selectedMap, 0);
      loadMap();
    }
  }
  if (!outdoorMapId(mapProfiles[selectedMap].id)) {
    stopMovement(L"Gathering needs an outdoor continent map.");
    return;
  }
  if (!client.state.valid || ((!client.state.health || client.state.ghost) &&
       IsDlgButtonChecked(mainWindow,REVIVE)!=BST_CHECKED)) {
    if(client.state.valid){
      stopMovement(L"Enable Corpse run before starting while dead.");
      return;
    }
    stopMovement(L"Cannot start gathering: check live character readings.");
    return;
  }
  if (!patrol.closed()) {
    stopMovement(L"Draw or load a closed patrol loop first.");
    return;
  }
  applyGatherToggles();
  gather.setFlyingRoute(flyingRoute);
  if (flyingRoute) {
    interactVk = readInteractVk();
    mountVk = readMountVk();
    if (mountVk <= 0) {
      stopMovement(L"Flying routes need a mount key bound to a flying mount.");
      return;
    }
    gather.setLoop(patrol);
    gather.setMountEnabled(true);
    keyboard.setInteractVk(interactVk);
    wasdInput.setInteractVk(interactVk);
    backgroundInput.setInteractVk(interactVk);
    keyboard.setMountVk(mountVk);
    wasdInput.setMountVk(mountVk);
    backgroundInput.setMountVk(mountVk);
    backgroundMouse = true;
    backgroundWasd = false;
    foregroundFlight = false;
    gatherMode = true;
    dpsMode = false;
    movementPid = client.pid;
    movementGuid = client.state.guid;
    harvestViaDll = dllHarvestChecked();
    harvestAttachAt = 0;
    harvestAttachFails = 0;
    if (!backgroundMouse && harvestViaDll)
      ensureHarvestBridge(client, GetTickCount64());
    countdownUntil = GetTickCount64() + 5000;
    armed = true;
    gatherHasGoal = false;
    lastFlightCmd = {};
    forwardStall = {};
    movementControls();
    movementStatus =
        L"DLL control starts in 5 seconds and keeps running in the foreground "
        L"or background until Stop or F8.";
    if (!harvestViaDll)
      movementStatus += L" DLL harvesting is off; interact key will be used.";
    SetWindowTextW(movementLabel, movementStatus.c_str());
    log(movementStatus);
    defenseTrace().start(appDir/L"logs",GetTickCount64(),client.pid,ICC_NAVIGATOR_GIT_SHA);
  resetGatherDiagnostics();
    moveDiag.event(GetTickCount64(),"defense","Gather keys 2 and 3. SpellHost disabled.");
    nav.prepare(client.state.position, 900.f);
    if (vmaps.loaded())
      vmaps.prepare(client.state.position);
    world.prewarm(client.state.position);
    flightCorridor.reset();
    patrolEscape = {};
    flightPlanner.reset();
    activeFlightPlan = {};
    flightPlanRequested = false;
    lastFlightPlanAt = 0;
    moveDiag.event(GetTickCount64(), "flight",
                   std::string("flying gather route armed; ground route skipped; ") +
                       (vmaps.loaded() ? "VMaps ready" : "VMaps missing") +
                       (terrain.enabled() ? "; terrain maps ready" : "; terrain maps missing") +
                       "; nav tiles " + std::to_string(nav.tileCount()));
    return;
  }
  lastSmooth = lastForeground = false;
  snapPatrolToMesh();
  routedPatrol = planRoutedPatrol(nav, patrol);
  if (!routedPatrol.drawn.points().empty())
    patrol = routedPatrol.drawn;
  defenseTrace().start(appDir/L"logs",GetTickCount64(),client.pid,ICC_NAVIGATOR_GIT_SHA);
  resetGatherDiagnostics();
  moveDiag.event(GetTickCount64(),"defense","Gather keys 2 and 3. SpellHost disabled.");
  moveDiag.setLoopPlan(routedPatrol);
  moveDiag.event(GetTickCount64(), "loop-plan", routedPatrol.message);
  navigatorLog().write("loop-plan", routedPatrol.message);
  for (const auto &adj : routedPatrol.adjustments) {
    std::ostringstream note;
    note << "point " << adj.index << " moved " << adj.yards << " yd";
    navigatorLog().write("loop-adjust", note.str());
  }
  for (const auto &leg : routedPatrol.legs) {
    std::ostringstream line;
    line << "leg straight=" << leg.straight << " path=" << leg.pathLength
         << " verts=" << leg.vertices << " partial=" << (leg.partial ? 1 : 0)
         << " complete=" << (leg.complete ? 1 : 0)
         << " tiles=" << leg.tilesLoaded << "/" << leg.tilesNeeded
         << " clearance=" << leg.clearanceTier
         << (leg.straightFallback ? " straight-fallback " : " ") << leg.message;
    navigatorLog().write("loop-leg", line.str());
  }
  if (!routedPatrol.complete) {
    stopMovement(widen("Cannot route the patrol loop: " + routedPatrol.message));
    return;
  }
  if (!routedPatrol.adjustments.empty()) {
    std::wostringstream note;
    note << L"point " << routedPatrol.adjustments.front().index << L" moved "
         << routedPatrol.adjustments.front().yards << L" yd";
    routeStatus = note.str();
  }
  gather.setLoop(routedPatrol.routed);
  interactVk = readInteractVk();
  mountVk = readMountVk();
  gather.setMountEnabled(mountVk > 0);
  keyboard.setInteractVk(interactVk);
  wasdInput.setInteractVk(interactVk);
  backgroundInput.setInteractVk(interactVk);
  keyboard.setMountVk(mountVk);
  wasdInput.setMountVk(mountVk);
  backgroundInput.setMountVk(mountVk);
  gatherMode = true;
  dpsMode = false;
  movementPid = client.pid;
  movementGuid = client.state.guid;
  harvestViaDll = dllHarvestChecked();
  harvestAttachAt = 0;
  harvestAttachFails = 0;
  if (harvestViaDll)
    ensureHarvestBridge(client, GetTickCount64());
  countdownUntil = GetTickCount64() + 5000;
  armed = true;
  gatherHasGoal = false;
  movementControls();
  movementStatus = harvestViaDll
      ? L"Gathering starts in 5 seconds. Harvest uses the DLL only. "
        L"Combat at a node dismounts, startattacks the attacker, "
        L"then harvests again. F8 stops."
      : L"Gathering starts in 5 seconds. DLL harvesting is off; the interact "
        L"key will be used. F8 stops.";
  SetWindowTextW(movementLabel, movementStatus.c_str());
  log(movementStatus);
}
void gatherTick(WowClient &client, uint64_t now) {
  if (harvestViaDll)
    ensureHarvestBridge(client, now);
  nearbyTick();
  auto scan = nearbyHistory.live(now, client.state);
  GatherObservation obs;
  obs.player = client.state;
  obs.selectedMapId = mapProfiles[selectedMap].id;
  if (scan)
    obs.scan = *scan;
  obs.swimming = client.state.movementValid ? client.state.swimming
                                            : nav.waterAt(client.state.position);
  static Position lastGatherPos{};
  static uint64_t lastGatherPosAt = 0;
  static float cruiseSpeed = 0;
  if (client.state.flying && lastGatherPosAt && now > lastGatherPosAt &&
      now-lastGatherPosAt <= 300) {
    float speed = 1000.f*gatherHorizontal(lastGatherPos,client.state.position) /
                  float(now-lastGatherPosAt);
    cruiseSpeed += .25f*(std::min(speed,45.f)-cruiseSpeed);
  } else cruiseSpeed = 0;
  obs.falling = client.state.movementValid
                    ? client.state.falling
                    : (lastGatherPosAt && now > lastGatherPosAt &&
                       now - lastGatherPosAt <= 400 &&
                       lastGatherPos.z - client.state.position.z >= 1.2f);
  obs.flying = client.state.flying;
  obs.pitch = client.state.pitch;
  obs.dllHarvestResult = dllHarvestResult;
  obs.dllHarvestGuid = dllHarvestGuid;
  dllHarvestGate.noteTarget(gather.targetGuid());
  if (!gather.targetGuid())
    clearDllHarvestState();
  lastGatherPos = client.state.position;
  lastGatherPosAt = now;
  GatherSkills skills;
  skills.readable = client.state.skillsReadable;
  skills.herbalism = client.state.herbalism;
  skills.mining = client.state.mining;
  skills.skinning = client.state.skinning;
  gather.setSkills(skills);
  gather.setUndergroundFilter([&](Position node) {
    if (!flyingRoute)
      return false;
    nav.prepare(node, 250.f);
    Position ground{};
    bool haveGround = nav.pick(node.x, node.y, node.z + 60.f, ground) ||
                      nav.pick(node.x, node.y, node.z, ground);
    world.prewarm(node);
    const auto groundTile = world.groundAt(node.x, node.y).terrain;
    if (haveGround && ground.z - node.z >= 8.f)
      return true;
    if (!world.isUnderCover(node)) return false;
    // A canopy above a herb need not obstruct a short, lateral approach.
    // Require a verified landing footprint and a clear incoming chord.
    if (!groundTile.known || groundTile.hole ||
        groundTile.z - node.z >= 8.f ||
        (groundTile.liquid && groundTile.water >= node.z - 1.f) ||
        gatherHorizontal(client.state.position, node) > 60.f)
      return true;
    return !spatial::nodeApproach(world, client.state.position, node).clear;
  });
  refreshMobThreats(now);
  auto routeFn = [&](Position a, Position b) {
    refreshHarvestHeartbeat();
    loadLoopTiles(nav, routedPatrol.complete ? routedPatrol.routed : patrol,
                  400.f);
    nav.prepare(a, 900.f);
    nav.prepare(b, 900.f);
    nav.prepareCorridor(a, b);
    Position snapped = b;
    std::string why;
    if (nav.snapHarvestGoal(b.x, b.y, b.z, snapped, &why))
      b = snapped;
    else if (!why.empty()) {
      RouteResult failed;
      failed.message = why;
      failed.goalUnderwater = why.find("underwater") != std::string::npos;
      moveDiag.route(now, "gather-score", failed);
      return failed;
    }
    refreshMobThreats(now);
    auto planned = nav.route(a, b);
    moveDiag.route(now, "gather-score", planned);
    return planned;
  };
  auto pickFn = [&](Position guess, Position &hit) {
    std::string why;
    if (nav.snapHarvestGoal(guess.x, guess.y, guess.z, hit, &why))
      return true;
    return nav.pick(guess.x, guess.y, guess.z, hit);
  };
  if (gatherStationaryPhase(gather.phase())) {
    if (gather.phase() != lastGatherPhase)
      harvestStop.reset();
    obs.harvestStopped = harvestStop.update(client.state.position, now);
    harvestStopSampleAt = now;
    harvestStopDiag =
        std::string("stop_wait_ms ") + std::to_string(harvestStop.waitedMs) +
        " speed " + std::to_string(harvestStop.speed) + " displacement " +
        std::to_string(harvestStop.displacement) +
        (harvestStop.timedOut ? " stop wait timed out" : "");
    static uint64_t lastStopLog = 0;
    if (!lastStopLog || now - lastStopLog >= 500) {
      navigatorLog().write("harvest",
                           std::string("stop gate ") + harvestStopDiag +
                               (obs.harvestStopped ? " ready" : " waiting"));
      lastStopLog = now;
    }
  } else {
    harvestStop.reset();
    harvestStopSampleAt = 0;
    dllHarvestTries = 0;
    dllHarvestRetry = false;
    dllHarvestCancelRetry = false;
    dllHarvestCastSeen = false;
    dllHarvestGate.clear();
  }
  if (gather.phase() != GatherPhase::Harvest || !gather.targetGuid()) {
    dllHarvestRetry = false;
    dllHarvestCancelRetry = false;
    dllHarvestGate.clear();
  }
  if (pendingKey) {
    const bool connected=backgroundInput.attachedTo(client.pid);
    if (!connected || !backgroundInput.keyPending() || now-pendingSince>=1000) {
      moveDiag.event(now,"defense",std::string("Key ")+char(pendingKey)+
        (!connected?" bridge disconnected":backgroundInput.keyPending()?
         " bridge completion timed out":" bridge press/release acknowledged"));
      pendingKey=0;
    }
  }
  const bool holdDefense = defense.update(obs,client.pid,now,[&](const std::string& msg){
    moveDiag.event(now,"defense",msg);
  },[&](int key){
    if(!moving||client.pid!=movementPid||client.state.guid!=movementGuid||
       client.state.castingSpellId||client.state.channelSpellId)return false;
    if (backgroundMouse && !postSteer()) {
      if (!backgroundInput.attachedTo(client.pid) || backgroundInput.harvestOnly() ||
          !backgroundInput.pulseKey(key)) {
        moveDiag.event(now,"defense","Combat key bridge busy or unavailable");
        return false;
      }
      pendingKey=key;
      pendingSince=now;
      return true;
    }
    HWND window=gameOverlay.findWindow(client.pid);
    DWORD owner=0;
    if(!window||!GetWindowThreadProcessId(window,&owner)||owner!=client.pid)return false;
    const unsigned scanCode=MapVirtualKeyW(UINT(key),MAPVK_VK_TO_VSC);
    if(!scanCode||!PostMessageW(window,WM_KEYDOWN,WPARAM(key),LPARAM(keyMessageLParam(scanCode,true))))return false;
    Sleep(55);
    if(!PostMessageW(window,WM_KEYUP,WPARAM(key),LPARAM(keyMessageLParam(scanCode,false)))){
      moveDiag.event(now,"defense","Key release failed. Check the client.");
      return false;
    }
    return true;
  });
  if (obs.defenseGuid && gather.interruptNode(now)) {
    clearDllHarvestState();
    moveDiag.event(now,"defense","Paused node guid="+std::to_string(gather.targetGuid()));
  }
  if(holdDefense){
    commandIdle();
    lastFlightCmd={};lastMotionCmd={};
    const bool healing=defense.finishing();
    if(healing&&!heldForHeal)moveDiag.event(now,"defense","Waiting for final key 3 and cast completion");
    heldForHeal=healing;
    recordMovementTick(now,client.state,healing?"PostCombatHeal":"DefenseWait",false);
    return;
  }
  if(heldForHeal)moveDiag.event(now,"defense","Final key hold ended");
  heldForHeal=false;
  const auto beforeStep = gather.phase();
  const auto interruptedGuid = gather.targetGuid();
  auto cmd = gather.step(obs, now, routeFn, pickFn);
  if (cmd.approachExit)
    moveDiag.event(now, "node-skip", std::string(cmd.approachExit) +
                    " guid=" + std::to_string(interruptedGuid));
  if(cmd.rejoinChanged){
    invalidateFlightPlan();patrolEscape={};forwardStall={};gatherHasGoal=false;
    moveDiag.event(now,"replan",cmd.status);
  }
  if (beforeStep != GatherPhase::Combat && gather.phase() == GatherPhase::Combat)
    clearDllHarvestState();
  if (beforeStep == GatherPhase::Combat && gather.phase()!=GatherPhase::Combat && interruptedGuid) {
    clearDllHarvestState();
    moveDiag.event(now,"defense",std::string(gather.targetGuid()==interruptedGuid ?
        "Resuming node guid=" : "Node no longer available guid=")+std::to_string(interruptedGuid));
  }
  if (!cmd.stopReason.empty()) {
    if (client.state.valid && !client.state.health)
      stopMovement(widen(cmd.stopReason));
    return;
  }
  if (!client.state.valid) {
    recordMovementTick(now, client.state, gatherPhaseName(cmd.phase),
                       cmd.interact);
    return;
  }
  if (cmd.recheckingNode) {
    commandIdle();
    lastFlightCmd = {};
    invalidateFlightPlan();
    forwardStall = {};
    patrolEscape = {};
    recordMovementTick(now, client.state, "RecheckNode", false);
    return;
  }
  if (cmd.phase != lastGatherPhase) {
    approachProgress = {};
    patrolEscape = {};
    invalidateFlightPlan();
    std::string stateReason =
        std::string(gatherPhaseName(cmd.phase)) + " | " + cmd.status;
    if (cmd.phase == GatherPhase::Dismount || cmd.phase == GatherPhase::Harvest)
      stateReason += harvestPoseDiag(client.state);
    moveDiag.event(now, "state", stateReason);
    lastGatherPhase = cmd.phase;
    gatherHasGoal = false;
    motion.stop();
  }
  bool forward = false;
  float headingError = 0;
  int turn = 0;
  auto beginPoints = [&](const std::vector<Position> &points) {
    route.points = points;
    route.complete = points.size() >= 2;
    motion.begin(points, client.state, now);
    motion.setOutdoor(true);
    motion.setKeyboardTurns(postSteer());
    liveReroute.reset(now, client.state.position);
    gatherHasGoal = route.complete;
  };
  if (cmd.faceNode) {
    headingError = RouteFollower::angle(
        std::atan2(cmd.face.y - client.state.position.y,
                   cmd.face.x - client.state.position.x) -
        client.state.facing);
    turn = std::abs(headingError) > 0.04f ? (headingError > 0 ? 1 : -1) : 0;
  } else if (flyingRoute &&
             (client.state.flying || cmd.phase == GatherPhase::Takeoff ||
              cmd.phase == GatherPhase::Descend ||
              ((cmd.phase == GatherPhase::Patrol ||
                cmd.phase == GatherPhase::Rejoin) &&
               (client.state.mounted || client.state.canFly || cmd.flying)))) {
    motion.stop();
    gatherHasGoal = false;
    FlightCommand fly;
    fly.aim = cmd.goal;
    if (!std::isfinite(fly.aim.x) || !std::isfinite(fly.aim.y) ||
        !std::isfinite(fly.aim.z) ||
        gatherHorizontal(client.state.position, fly.aim) > 250.f) {
      fly.aim = gather.patrolGoal();
      if (!std::isfinite(fly.aim.x) ||
          gatherHorizontal(client.state.position, fly.aim) > 250.f) {
        fly.aim = client.state.position;
        fly.aim.z += 8.f;
      }
    }
    fly.dist3d = gatherDistance3d(client.state.position, fly.aim);
    fly.headingError =
        flightHeadingError(client.state.position, fly.aim, client.state.facing);
    fly.forward = cmd.moving;
    fly.ascend = cmd.ascend;
    fly.descend = cmd.descend;
    fly.back = cmd.back;
    fly.mount = cmd.mount;
    fly.state = gather.flightState();
    fly.status = cmd.status;
    lastMotionCmd.vmapHit.clear();
    lastSpatialHit = {};
    lastCorridor = {};
    nav.prepare(client.state.position, 400.f);
    refreshHarvestHeartbeat();
    world.prewarm(client.state.position);
    if (gatherHorizontal(client.state.position, fly.aim) <= 250.f)
      world.prewarm(fly.aim);
    refreshHarvestHeartbeat();
    // A harvest can change phase one tick before the flight controller
    // leaves Land. Keep departure independent of all transit overrides.
    const bool patrolAir = client.state.flying &&
        (cmd.phase == GatherPhase::Patrol || cmd.phase == GatherPhase::Rejoin);
    const bool nodeFlight = client.state.flying && cmd.phase == GatherPhase::Descend &&
                            gather.targetGuid();
    if (!patrolAir && !nodeFlight) {
      patrolEscape = {};
      forwardStall = {};
    }
    const bool launching = cmd.phase == GatherPhase::Takeoff ||
                           flightVerticalDeparture(fly.state);
    if (launching) {
      const auto ground = world.groundAt(client.state.position.x, client.state.position.y);
      gather.setTakeoffClearZ(ground.terrain.hasFlightSurface()
                                  ? ground.terrain.flightSurface() + kFlightTakeoffClearYards
                                  : -1e9f);
    }
    float corridorTop = -1e9f;
    bool haveCorridor = false;
    const float nodeHoriz =
        gather.targetGuid()
            ? gatherHorizontal(client.state.position, gather.targetPosition())
            : 1e9f;
    const bool nearNode = nodeFlight && nodeHoriz <= kFlightApproachHorizYards;
    if (nodeFlight && approachProgress.expired(gather.targetGuid(),
            gatherDistance3d(client.state.position, gather.targetPosition()), now)) {
      invalidateFlightPlan();
      gather.abandonAndAdvance(now, "No progress toward node. Rejoining.");
      commandIdle();
      moveDiag.event(now, "flight", "Node approach stalled for 6.5 seconds");
      return;
    }
    if (!nodeFlight)
      approachProgress = {};
    const auto approach = nearNode && !launching && !fly.back
        ? spatial::nodeApproach(world, client.state.position, gather.targetPosition())
        : spatial::NodeApproach{};
    const bool approachTravel = nodeFlight && !launching && !approach.centered &&
                                fly.state != FlightSubState::Land;
    if (nodeFlight && !approachTravel) {
      patrolEscape = {};
      forwardStall = {};
    }
    auto noteCorridor = [&](float top) {
      corridorTop = std::max(corridorTop, top);
      haveCorridor = true;
    };
    if (vmaps.loaded()) {
      vmaps.prepare(client.state.position);
      refreshHarvestHeartbeat();
    }
    Position sampleAim = fly.aim;
    const float sampleSpan =
        gatherHorizontal(client.state.position, sampleAim);
    if (sampleSpan > kFlightLookaheadYards) {
      const float scale = kFlightLookaheadYards / sampleSpan;
      sampleAim.x = client.state.position.x +
                    (sampleAim.x - client.state.position.x) * scale;
      sampleAim.y = client.state.position.y +
                    (sampleAim.y - client.state.position.y) * scale;
    }
    for (int s = 1; !launching && !nearNode && !patrolEscape.active && s <= 8; ++s) {
      refreshHarvestHeartbeat();
      const float t = float(s) / 8.f;
      const float cx =
          client.state.position.x + (sampleAim.x - client.state.position.x) * t;
      const float cy =
          client.state.position.y + (sampleAim.y - client.state.position.y) * t;
      const float sideX = -(sampleAim.y - client.state.position.y);
      const float sideY = sampleAim.x - client.state.position.x;
      const float sideLen = std::sqrt(sideX * sideX + sideY * sideY);
      const float ox = sideLen > 0.1f ? 8.f * sideX / sideLen : 0.f;
      const float oy = sideLen > 0.1f ? 8.f * sideY / sideLen : 0.f;
      const float samples[3][2] = {{cx, cy}, {cx + ox, cy + oy}, {cx - ox, cy - oy}};
      for (const auto &xy : samples) {
        Position ground{};
        if (nav.pick(xy[0], xy[1], client.state.position.z + 40.f, ground) ||
            nav.pick(xy[0], xy[1], client.state.position.z, ground))
          noteCorridor(ground.z);
        const float cruise =
            world.lowCruiseAltitude(xy[0], xy[1], client.state.position.z);
        if (cruise > -1e8f)
          noteCorridor(cruise - kFlightCruiseClearYards);
        else {
          const float top =
              world.columnTop(xy[0], xy[1], client.state.position.z);
          if (top > -1e8f)
            noteCorridor(top);
        }
      }
    }
    if (haveCorridor && nodeHoriz > kFlightApproachHorizYards) {
      // Keep the approach on the low cruise lane. Raising transit to a
      // canopy crown sent Descend climbing into Sholazarhugecanopy_Tree03.
      const float transit = corridorTop + kFlightCruiseClearYards;
      applyTransitAltitude(fly, client.state.position.z, transit,
                           patrolAir && checkedForgeRoute && !levelFlightZ &&
                           fly.state == FlightSubState::Cruise);
    }
    const Position routeAim = fly.aim;
    FlightProbeHit probes[18]{};
    int probeCount = 0;
    bool avoided = false;
    if (!launching && !approach.clear && !patrolEscape.active && vmaps.loaded()) {
      const float aimYaw =
          std::atan2(fly.aim.y - client.state.position.y,
                     fly.aim.x - client.state.position.x);
      const float yaws[] = {aimYaw, client.state.facing};
      const float laterals[] = {0.f, 0.50f, -0.50f};
      const float heights[] = {2.0f, 8.0f, 14.0f};
      VmapHit nearestHit{};
      for (float yaw : yaws) {
        for (float lateral : laterals) {
          for (float height : heights) {
            if (probeCount >= 18)
              break;
            Position from = client.state.position;
            from.z += height;
            Position ahead{from.x + 34.f * std::cos(yaw + lateral),
                           from.y + 34.f * std::sin(yaw + lateral), from.z};
            auto hit = vmaps.raycast(from, ahead);
            FlightProbeHit probe;
            probe.hit = hit.hit;
            probe.distance = hit.hit ? hit.distance : 1e9f;
            probe.obstacleTop = hit.obstacleTop;
            probe.lateral = lateral;
            probe.vertical = height;
            if (hit.hit) {
              Position sample = flightCanopySample(hit.point, from);
              Position sky{sample.x, sample.y, hit.point.z + 70.f};
              Position low{sample.x, sample.y, hit.point.z - 4.f};
              auto top = vmaps.raycast(sky, low);
              if (top.hit)
                probe.obstacleTop = std::max(probe.obstacleTop, top.point.z);
              if (!nearestHit.hit || hit.distance < nearestHit.distance)
                nearestHit = hit;
            }
            probes[probeCount++] = probe;
          }
        }
      }
      auto avoid = chooseFlightClearance(client.state.position, fly.aim,
                                         client.state.facing, probes, probeCount);
      if (nearestHit.hit) {
        vmaps.rememberHit(nearestHit);
        lastMotionCmd.vmapHit = nearestHit.model.empty() ? "flight obstacle"
                                                         : nearestHit.model;
        lastSpatialHit.state = spatial::QueryState::Hit;
        lastSpatialHit.source = spatial::HitSource::VMapModel;
        lastSpatialHit.distance = nearestHit.distance;
        lastSpatialHit.point = nearestHit.point;
        lastSpatialHit.obstacleTop = nearestHit.obstacleTop;
        lastSpatialHit.model = nearestHit.model;
      }
      // A tree beyond the landing point should not block a clear drop.
      if (!activeFlightPlan.valid && avoid.blocked &&
          (cmd.phase != GatherPhase::Descend ||
           avoid.hitDistance <= nodeHoriz + 1.f)) {
        avoided = true;
        if (nearestHit.hit)
          nearestHit.obstacleTop = avoid.obstacleTop;
        applyFlightAvoidance(fly, client.state.position, avoid);
        if (now - lastAvoidEventAt >= 1000) {
          moveDiag.event(now, "flight", fly.status);
          lastAvoidEventAt = now;
        }
      } else if (!nearestHit.hit) {
        VmapHit none{};
        vmaps.rememberHit(none);
      }
    }
    if (approach.clear) {
      // Never let a cached, snapped cruise endpoint override a clear herb.
      fly.aim = approach.aim;
      const float dz = client.state.position.z - gather.targetPosition().z;
      const bool land = approach.centered && flightCanCommitLand(nodeHoriz, dz);
      fly.state = land ? FlightSubState::Land : FlightSubState::Descend;
      fly.ascend = !land && fly.aim.z > client.state.position.z + .8f;
      fly.descend = land || client.state.position.z > fly.aim.z + .8f;
      fly.status = land ? "Landing at node." : "Direct node approach.";
      if (lastFlightCmd.status != fly.status)
        moveDiag.event(now, "flight", fly.status);
    } else if (nearNode && !launching && !fly.back) {
      // A blocked landing leg needs a detour even inside the old 6 yd cutoff.
      fly.state = FlightSubState::Descend;
    }
    bool holdFlight = false;
    const Position here = client.state.position;
    const bool follow = !patrolEscape.active && !launching && client.state.flying && !approach.clear && !fly.back &&
                        (fly.state == FlightSubState::Cruise ||
                         fly.state == FlightSubState::Descend);
    if (follow) {
      auto limit = [&](Position target, float yards) {
        const float d = spatial::flightPlanDist(here, target);
        if (d <= yards)
          return target;
        const float t = yards / d;
        return Position{here.x + t * (target.x - here.x),
                        here.y + t * (target.y - here.y),
                        here.z + t * (target.z - here.z)};
      };
      // Keep a temporary avoidance turn out of the persistent route goal.
      Position goal = limit(avoided ? routeAim : fly.aim, 64.f);
      // Keep the selected side of a bypass while the route projection moves.
      if (patrolAir && activeFlightPlan.valid && activeFlightPlan.detour &&
          spatial::flightPlanDist(here,activeFlightPlan.goal)>12.f &&
          spatial::flightPlanDist(goal,activeFlightPlan.goal)<40.f)
        goal=activeFlightPlan.goal;
      spatial::FlightPlan result;
      const bool received = flightPlanner.takeLatest(result);
      if (received) {
        flightPlanRequested = false;
        const auto reject = spatial::flightReject(result, here, goal, nearNode);
        if (patrolAir && result.partial && reject && !activeFlightPlan.valid)
          partialHoldUntil=now+650;
        if (((reject || result.detour || result.partial) && now - lastPlanRejectAt >= 1000) || result.planningMs >= 250) {
          lastPlanRejectAt = now;
          moveDiag.event(now, "flight", std::string("plan=") +
              (reject ? reject : result.detour ? "bypass" : result.partial ? "partial" : "accepted") + " ms=" + std::to_string(result.planningMs) +
              " expanded=" + std::to_string(result.expanded) +
              " shift=" + std::to_string(spatial::flightPlanDist(result.goal,goal)));
        }
        if (!reject && !(result.partial && activeFlightPlan.valid && !activeFlightPlan.partial &&
                         !spatial::flightReject(activeFlightPlan,here,goal,nearNode)))
          activeFlightPlan = std::move(result);
      }
      if (activeFlightPlan.valid && spatial::flightReject(activeFlightPlan,here,goal,nearNode)) {
        if (patrolAir && activeFlightPlan.partial) partialHoldUntil=now+650;
        activeFlightPlan = {};
      }
      if (activeFlightPlan.valid) {
        bool clear = false;
        const float horizon = patrolAir && !nearNode && !avoided ?
            std::clamp(cruiseSpeed*1.1f,14.f,32.f) : 14.f;
        float previousLook = 100.f;
        for (float look : {horizon, 22.f, 14.f, 10.f, 6.f, 3.f, 1.f}) {
          if (look >= previousLook) continue;
          previousLook = look;
          Position aim = spatial::flightPurePursuit(here, activeFlightPlan.points, look);
          if (spatial::flightPlanDist(here, aim) < 0.2f ||
              !spatial::flightChordFits(activeFlightPlan,here,aim) ||
              !spatial::flightWorldClear(world, here, aim))
            continue;
          fly.aim = aim;
          fly.ascend = aim.z > here.z + 1.2f;
          fly.descend = aim.z < here.z - 1.2f;
          fly.status = activeFlightPlan.partial ? "Following a partial 3D flight path."
                                               : "Following the 3D flight path.";
          clear = true;
          break;
        }
        if (!clear)
          activeFlightPlan = {};
      }
      const bool stalled = corridorProgress.stalled(here, now);
      if (!flightPlanRequested && (!lastFlightPlanAt || now - lastFlightPlanAt >= 250) &&
          (!activeFlightPlan.valid || stalled ||
           spatial::flightPlanDist(lastFlightPlanGoal, goal) >
               (patrolAir && !activeFlightPlan.partial ? 16.f : 8.f))) {
        flightPlanner.request(here, goal, patrolAir);
        flightPlanRequested = true;
        lastFlightPlanGoal = goal;
        lastFlightPlanAt = now;
      }
      if (!activeFlightPlan.valid) {
        // Continue along a short checked chord while the worker warms up.
        fly.aim = limit(fly.aim, 8.f);
        holdFlight = (patrolAir && now<partialHoldUntil) || (nearNode && !avoided) ||
                     !spatial::flightWorldClear(world, here, fly.aim);
        if (holdFlight) {
          fly.ascend = fly.descend = false;
          fly.status = "Holding for a clear flight path.";
        }
      }
      if (cmd.phase == GatherPhase::Patrol && !holdFlight && !avoided) {
        if (previousCruiseAt && now > previousCruiseAt) {
          const Position blended = flightBlendAim(here, lastFlightCmd.aim, fly.aim,
                                                  (now - previousCruiseAt) * .001f);
          if (spatial::flightPlanDist(blended, fly.aim) > .05f &&
              spatial::flightChordFits(activeFlightPlan,here,blended) &&
              spatial::flightWorldClear(world, here, blended))
            fly.aim = blended;
        }
        previousCruiseAt = now;
      } else {
        previousCruiseAt = 0;
      }
      lastCorridor.valid = activeFlightPlan.valid;
      lastCorridor.cached = activeFlightPlan.valid && !received;
      lastCorridor.aim = fly.aim;
    } else if (flightPlanRequested || activeFlightPlan.valid) {
      invalidateFlightPlan();
    }
    if (!follow) {
      previousCruiseAt = 0;
      corridorProgress = {};
    }
    const bool wasEscaping = patrolEscape.active;
    const bool wedged = forwardStall.update(here,lastFlightCmd.aim,
        (patrolAir || approachTravel) && !launching && !wasEscaping &&
        lastFlightCmd.forward,now);
    if(wedged){
      invalidateFlightPlan();
      patrolEscape.anchor=here;
      patrolEscape.blockedAt=now-320;
      holdFlight=true;
      moveDiag.event(now,"flight","Forward stall: rejected repeated corridor");
    }
    auto exitClear = [&](Position a, Position b) {
      if(forwardStall.retrying(a,b,now))return false;
      if (!spatial::flightWorldClear(world, a, b))
        return false;
      if (b.z < a.z) {
        const auto floor = world.groundAt(b.x, b.y).terrain;
        if (!floor.hasFlightSurface() || b.z < floor.flightSurface() + 5.f)
          return false;
      }
      return true;
    };
    const bool escaping = (patrolAir || approachTravel) && patrolEscape.update(
        here, routeAim, client.state.facing, now,
        wedged || (patrolAir && (holdFlight || fly.back)), exitClear);
    if (escaping) {
      if (!wasEscaping) {
        invalidateFlightPlan();
        moveDiag.event(now, "unstick", approachTravel ? "Blocked node approach, trying a clear exit" : patrolEscape.vertical
                           ? "Blocked patrol, changing altitude"
                           : "Blocked patrol, following clear side exit");
      }
      fly.state = FlightSubState::Cruise;
      fly.aim = patrolEscape.target;
      fly.back = false;
      fly.ascend = patrolEscape.vertical && fly.aim.z > here.z;
      fly.descend = patrolEscape.vertical && fly.aim.z < here.z;
      fly.headingError = patrolEscape.vertical ? 0.f :
          flightHeadingError(here, fly.aim, client.state.facing);
      fly.forward = !patrolEscape.vertical && std::abs(fly.headingError) < .22f;
      if (fly.forward) {
        Position ahead{here.x + 4.f * std::cos(client.state.facing),
                       here.y + 4.f * std::sin(client.state.facing), here.z};
        fly.forward = exitClear(here, ahead);
      }
      fly.status = approachTravel ? "Clearing a blocked node approach." : "Clearing a blocked patrol leg.";
    } else if (wasEscaping) {
      // Reacquire the route next tick. Never reuse the unchecked raw aim.
      fly.forward = fly.ascend = fly.descend = fly.back = false;
      fly.headingError = 0;
    } else if (fly.back || fly.state == FlightSubState::StuckRecover) {
      // The controller requests a timed back-out. Check the space behind
      // the character before reversing near a trunk.
      if ((patrolAir || nodeFlight || launching) && fly.back) {
        Position rear{here.x - 4.f * std::cos(client.state.facing),
                      here.y - 4.f * std::sin(client.state.facing), here.z};
        fly.back = exitClear(here, rear);
      }
      fly.forward = false;
      Position above{here.x, here.y, here.z + 4.f};
      if (fly.ascend && !spatial::flightWorldClear(world, here, above))
        fly.ascend = false;
    } else if (launching) {
      fly.forward = fly.descend = false;
      if (fly.state != FlightSubState::Ascend)
        fly.headingError = 0;
      if (fly.ascend) {
        const Position head{here.x, here.y, here.z + 1.f};
        const Position above{here.x, here.y, here.z + 5.f};
        const auto ceiling = world.raycast(head, above);
        if (ceiling.state == spatial::QueryState::Hit) {
          lastSpatialHit = ceiling;
          fly.ascend = false;
          fly.status = "Takeoff blocked overhead. Waiting for back-out.";
          if (lastFlightCmd.status != fly.status)
            moveDiag.event(now, "flight", fly.status);
        }
      }
    } else if (approach.clear && approach.centered) {
      fly.forward = false;
      fly.headingError = 0;
      // Look straight along a clear column. Leave the last few yards to
      // stationary controls so a small pitch error cannot overshoot the node.
      if (smoothMode() && !postSteer() && client.state.flying &&
          fly.state == FlightSubState::Descend && !holdFlight &&
          std::abs(fly.aim.z - here.z) > 8.f && (fly.ascend || fly.descend)) {
        Position vertical{here.x, here.y, fly.aim.z};
        if (world.segmentClear(here, vertical) &&
            spatial::flightWorldClear(world, here, vertical)) {
          fly.aim = vertical;
          fly.forward = true;
        }
      }
    } else if (!avoided && fly.state == FlightSubState::Land &&
               client.state.flying) {
      fly.headingError = 0;
      fly.forward = false;
      fly.descend = true;
      fly.ascend = false;
    } else {
      fly.headingError = flightHeadingError(client.state.position, fly.aim,
                                            client.state.facing);
      fly.forward = !holdFlight && cmd.moving && fly.state != FlightSubState::Ascend &&
                    std::abs(fly.headingError) <= WasdSteering::kSharp;
    }
    // During a turn the steering backend can hold W. Do not descend
    // vertically into a ledge just because the diagonal is unobstructed.
    if (approach.clear && !approach.centered && fly.descend) {
      Position below{here.x, here.y, std::max(fly.aim.z, here.z - 4.f)};
      if (!world.segmentClear(here, below))
        fly.descend = false;
    }
    fly.wideTurn = patrolAir && !nearNode && !avoided && !escaping &&
        !holdFlight && fly.state==FlightSubState::Cruise && activeFlightPlan.valid;
    if (fly.wideTurn && fly.forward && std::abs(fly.headingError)>.30f) {
      const float travel = std::clamp(cruiseSpeed*.42f,5.f,15.f);
      const float horizontal = travel*std::cos(client.state.pitch);
      Position ahead{here.x+horizontal*std::cos(client.state.facing),
                     here.y+horizontal*std::sin(client.state.facing),
                     here.z+travel*std::sin(client.state.pitch)};
      if (!exitClear(here,ahead)) fly.forward=false;
    }
    // Final guard after smoothing, cached paths and escape selection.
    if (client.state.flying && world.terrainReady()) {
      const float span = gatherHorizontal(here, fly.aim);
      const int count = std::max(1, int(std::ceil(span / 3.f)));
      float minimum = -1e9f;
      for (int i = 0; i <= count; ++i) {
        const float t = float(i) / count;
        auto g = world.groundAt(here.x + t*(fly.aim.x - here.x),
                                here.y + t*(fly.aim.y - here.y)).terrain;
        if (g.known && g.liquid)
          minimum = std::max(minimum, g.water + (patrolAir ? kFlightCruiseClearYards : 2.f));
      }
      if (minimum > -1e8f && (fly.aim.z < minimum || here.z < minimum ||
                             (fly.descend && here.z < minimum + 2.f))) {
        fly.descend = fly.back = false;
        fly.aim.z = std::max(minimum, fly.aim.z);
        if (here.z < minimum || client.state.pitch < -.08f ||
            !spatial::flightWorldClear(world, here, fly.aim)) {
          fly.forward = false;
          Position above{here.x, here.y, here.z + 4.f};
          fly.ascend = here.z < minimum && world.segmentClear(here, above);
        }
        fly.status = "Keeping clear of water";
      }
    }
    // Check actual travel direction too. Forward input may continue
    // through a turn even when the desired path is tangent to the wall.
    bool workshopHold=false;
    if(client.state.flying && world.flightMap==571){
      Position ahead=here;
      float step=fly.forward?10.f:(fly.back?-6.f:0.f);
      ahead.x+=step*std::cos(client.state.facing);
      ahead.y+=step*std::sin(client.state.facing);
      ahead.z-=fly.descend?4.f:0.f;
      float roof=std::max(spatial::workshopBarrier(571,here,ahead),
                          spatial::workshopBarrier(571,here,fly.aim));
      if(roof>-1e8f && (fly.forward||fly.back||fly.descend||here.z<roof)){
        workshopHold=true;
        fly.forward=fly.back=fly.descend=false;
        fly.aim={here.x,here.y,std::max(here.z,roof+5.f)};
        fly.headingError=0;
        fly.ascend=here.z<roof+4.f && world.segmentClear(here,fly.aim);
        fly.status="Wintergrasp workshop clearance";
        if(lastFlightCmd.status!=fly.status)
          moveDiag.event(now,"flight",fly.status);
      }
    }
    lastMotionCmd.forwardGate = workshopHold ? "workshop clearance" : escaping ? "patrol escape" :
        holdFlight ? "blocked flight corridor" : "";
    fly.dist3d = gatherDistance3d(here, fly.aim);
    headingError = fly.headingError;
    forward = fly.forward;
    lastFlightCmd = fly;
    lastMotionCmd.aim = fly.aim;
    lastMotionCmd.headingError = fly.headingError;
    commandFlightSteer(fly, client.state, now);
    if (smoothMode() && smoothFlight.failed()) {
      commandIdle();
      lastFlightCmd={};
      previousCruiseAt=0;
      invalidateFlightPlan();
      const std::string axis=smoothFlight.fault();
      if (!smoothFlight.recover(now)) {
        stopMovement(widen("Steering stopped after two retries. No response from "+axis+"."));
        return;
      }
      moveDiag.event(now,"state","Steering recovery "+std::to_string(smoothFlight.retries())+
          " after missing "+axis+" response. Holding movement and replanning.");
      recordMovementTick(now,client.state,"SteeringRecovery",false);
      return;
    }
  } else if (cmd.moving) {
    if (cmd.phase == GatherPhase::Patrol) {
      const bool airborne =
          gatherHoldRouteWhileAirborne(obs.falling, lastJumpAt, now);
      if (gather.notePatrolOscillation(now, client.state.position)) {
        gatherHasGoal = false;
        motion.stop();
        moveDiag.event(now, "patrol",
                       "oscillation; skipped ahead on the loop s=" +
                           std::to_string(int(gather.progress())));
      }
      if (!motion.active() && !airborne) {
        loadLoopTiles(nav, routedPatrol.complete ? routedPatrol.routed : patrol,
                      400.f);
        auto slice = buildPatrolRoute(nav, gather.loop(), client.state.position,
                                      gather.progress());
        slice = prunePathZigzags(slice);
        if (slice.size() >= 2) {
          gatherGoal = slice.back();
          beginPoints(slice);
          const float lateral =
              patrolLoopLateral(gather.loop(), client.state.position,
                                gather.progress());
          moveDiag.event(now, "patrol-slice",
                         std::string(lateral > kPatrolOnLoopYards
                                         ? "joining routed loop from player, "
                                         : "following routed loop, ") +
                             std::to_string(slice.size()) + " points s=" +
                             std::to_string(int(gather.progress())) +
                             " lateral=" + std::to_string(lateral));
        }
      } else if (!airborne &&
                 motion.distanceToRoute(client.state.position) > 4.2f) {
        auto rebuilt = buildPatrolRoute(nav, gather.loop(), client.state.position,
                                        gather.progress());
        rebuilt = prunePathZigzags(rebuilt);
        if (rebuilt.size() >= 2) {
          gatherGoal = rebuilt.back();
          route.points = rebuilt;
          route.complete = true;
          motion.replace(rebuilt, client.state, now);
          motion.setOutdoor(true);
          motion.setKeyboardTurns(postSteer());
          gatherHasGoal = true;
          moveDiag.event(now, "patrol-slice",
                         "rebuilt patrol from current position, " +
                             std::to_string(rebuilt.size()) + " points");
        } else {
          Position back = nearestForwardLoopPoint(
              gather.loop(), client.state.position, gather.progress());
          applyLiveRoute(client, back, now, false);
        }
      }
      if (gatherHasGoal &&
          !gatherHoldRouteWhileAirborne(obs.falling, lastJumpAt, now))
        maybeReplanForMobs(client, gatherGoal, now);
      if (gatherHasGoal) {
        std::wstring stopReason;
        if (!driveMotion(client, gatherGoal, now, forward, headingError, turn,
                         stopReason)) {
          if (!moving)
            return;
          gatherHasGoal = false;
          motion.stop();
        } else if (stopReason == L"arrived") {
          gatherHasGoal = false;
          motion.stop();
          forward = false;
        }
      }
    } else {
      if (!gatherHasGoal) {
        const bool nodeLeg = cmd.phase == GatherPhase::GoToNode;
        const bool airborne =
            gatherHoldRouteWhileAirborne(obs.falling, lastJumpAt, now);
        if (airborne) {
          moveDiag.event(now, "replan",
                         "holding route while airborne or just after a jump");
        } else if (nodeLeg &&
            !gatherNeedsNodeRoute(client.state.position,
                                  gather.targetPosition(),
                                  gather.approachPosition())) {
          gatherHasGoal = false;
          motion.stop();
        } else {
          loadLoopTiles(nav, routedPatrol.routed, 400.f);
          nav.prepareCorridor(client.state.position, cmd.goal);
          route = nav.route(client.state.position, cmd.goal);
          if (route.points.size() >= 2)
            route.points = prunePathZigzags(route.points);
          moveDiag.route(now, nodeLeg ? "node-detour" : "rejoin", route);
          gatherGoal = cmd.goal;
          if (nodeLeg && routeUsable(route) &&
              !gatherDetourAcceptable(route.straightDistance, route.distance)) {
            gather.abandonAndAdvance(
                now, "Node route detours too far; rejoining the loop.");
            gatherHasGoal = false;
            motion.stop();
          } else if (routeUsable(route)) {
            beginPoints(route.points);
          }
        }
      }
      if (gatherHasGoal) {
        std::wstring stopReason;
        if (!driveMotion(client, cmd.goal, now, forward, headingError, turn,
                         stopReason)) {
          if (!moving)
            return;
          gatherHasGoal = false;
          motion.stop();
        } else if (stopReason == L"arrived") {
          gatherHasGoal = false;
          motion.stop();
          forward = false;
        }
      }
    }
  } else {
    gatherHasGoal = false;
    motion.stop();
  }
  if (harvestBridgeStarted || backgroundInput.attached())
    backgroundInput.heartbeat();
  if (backgroundWasd)
    wasdInput.heartbeat();
  nav.expireBlocked(now);
  static uint64_t turnWatchAt = 0;
  static float turnWatchFacing = 0;
  static int turnFallback = 0;
  static float lastFacing = 0;
  const float facingDelta = RouteFollower::angle(client.state.facing - lastFacing);
  lastFacing = client.state.facing;
  const bool turningInPlace =
      !smoothMode() && !forward && std::abs(headingError) > 0.18f && !postSteer();
  if (!turningInPlace) {
    turnWatchAt = 0;
    turnFallback = 0;
  } else if (!turnWatchAt) {
    turnWatchAt = now;
    turnWatchFacing = client.state.facing;
  } else if (now - turnWatchAt >= 500 &&
             std::abs(RouteFollower::angle(client.state.facing - turnWatchFacing)) <
                 0.087f) {
    turnFallback = std::min(turnFallback + 1, 2);
    turnWatchAt = now;
    turnWatchFacing = client.state.facing;
    moveDiag.event(now, "turn",
                   turnFallback == 1 ? "mouse turn stalled; keyboard turn"
                                     : "keyboard turn stalled; walk arc");
  }
  static bool stallEpisode = false;
  static Position stallMark{};
  static Position stallAnchor{};
  static uint64_t stallAnchorAt = 0;
  const bool stalled = !flyingRoute && lastMotionCmd.stallMs >= 900.f &&
                       lastMotionCmd.stallDisp < 0.5f &&
                       std::abs(headingError) < 0.35f &&
                       lastMotionCmd.vmapHit.empty() &&
                       !gatherStationaryPhase(cmd.phase);
  if (!stalled) {
    if (stallEpisode &&
        harvestHorizontal(client.state.position, stallMark) > 2.f)
      stallEpisode = false;
    stallAnchorAt = 0;
  } else {
    if (!stallAnchorAt) {
      stallAnchor = client.state.position;
      stallAnchorAt = now;
    }
    const bool sameSpot =
        stallEpisode && harvestHorizontal(client.state.position, stallMark) <= 2.f;
    if (!sameSpot) {
      Position back{};
      const bool slope = slopeStall(stallAnchor, client.state.position) ||
                         std::fabs(client.state.position.z - stallAnchor.z) >= 0.35f;
      if (slope && downhillBackoffPoint(route.points, client.state.position, back)) {
        gatherGoal = back;
        gatherHasGoal = true;
        motion.begin({client.state.position, back}, client.state, now);
        motion.setOutdoor(true);
        stallEpisode = true;
        stallMark = client.state.position;
        moveDiag.event(now, "slope", "stall on slope; backing downhill before replan");
      } else {
        nav.markBlocked(client.state.position, 2.f, now + 20000);
        moveDiag.event(now, "blocked", "marked stall spot blocked for replan");
        gatherHasGoal = false;
        motion.stop();
        stallEpisode = true;
        stallMark = client.state.position;
      }
    }
  }
  int dx = 0;
  const bool flyingDrive =
      flyingRoute && (client.state.flying || cmd.phase == GatherPhase::Takeoff ||
                      cmd.phase == GatherPhase::Descend ||
                      ((cmd.phase == GatherPhase::Patrol ||
                        cmd.phase == GatherPhase::Rejoin) &&
                       (client.state.mounted || client.state.canFly ||
                        cmd.flying)));
  if (!postSteer() && turnFallback == 0 && (!flyingDrive || cmd.faceNode)) {
    dx = mouseSteering.step(client.state.facing, headingError, turn != 0, now);
    if (mouseSteering.blocksForward())
      forward = false;
  }
  if (turnFallback == 2 && !flyingDrive && !lastMotionCmd.corridorBlocked)
    forward = true;
  const bool harvestHold = gatherStationaryPhase(cmd.phase) && !cmd.moving;
  if (harvestHold) {
    forward = false;
    if (!cmd.faceNode) dx = 0;
    turn = 0;
    if (!cmd.faceNode)
      headingError = 0;
  }
  if (flyingDrive && !harvestHold && !cmd.faceNode) {
    // Flight keys were already posted above.
  } else if (!postSteer() && turnFallback > 0 && !harvestHold)
    keyboard.commandTurn(forward, headingError > 0 ? 1 : -1);
  else
    commandSteer(forward, dx, client.state.facing, headingError, now,
                 cmd.faceNode);
  if (harvestHold) {
    lastFlightCmd.forward = lastFlightCmd.ascend = lastFlightCmd.descend = false;
    lastFlightCmd.back = false;
  }
  static uint64_t lastKeyRepeatAt = 0;
  static Position lastSpeedPos{};
  static uint64_t lastSpeedAt = 0;
  float liveSpeed = 0;
  if (lastSpeedAt && now > lastSpeedAt) {
    liveSpeed = harvestHorizontal(client.state.position, lastSpeedPos) /
                (float(now - lastSpeedAt) / 1000.f);
  }
  lastSpeedPos = client.state.position;
  lastSpeedAt = now;
  if (postSteer() && forward && liveSpeed < 0.25f &&
      (!lastKeyRepeatAt || now - lastKeyRepeatAt >= 200)) {
    wasdInput.repeatHeld();
    lastKeyRepeatAt = now;
  }
  lastTurnMethod = foregroundFlight ? "foreground-smooth" : backgroundMouse ? "dll-smooth" : turnFallback == 0 ? "mouse" : turnFallback == 1 ? "keys" : "arc";
  lastFacingDelta = facingDelta;
  const bool harvestWatch =
      cmd.phase == GatherPhase::Harvest && dllHarvestAt &&
      dllHarvestGuid == gather.targetGuid();
  if (cmd.mount)
    pulseMount();
  if (cmd.attack && cmd.attackGuid)
    startAttack(cmd.attackGuid, now);
  if (gather.completedHarvests() > lastCompletedHarvests) {
    lastCompletedHarvests = gather.completedHarvests();
    moveDiag.event(now, "harvest-done",
                   "completed node harvests=" +
                       std::to_string(lastCompletedHarvests));
  }
  if ((cmd.interact && obs.harvestStopped) || dllHarvestRetry || harvestWatch) {
    const int triesBefore = dllHarvestTries;
    harvestInteract(client, cmd, now);
    if (dllHarvestTries > triesBefore)
      moveDiag.event(now, "harvest-attempt",
                     std::string("dll harvest call ") +
                         std::to_string(dllHarvestTries) + " " +
                         narrow(gatherClickDiag) + harvestPoseDiag(client.state) +
                         " " + narrow(backgroundInput.harvestDetail()));
  }
  recordMovementTick(now, client.state, gatherPhaseName(cmd.phase),
                     cmd.interact);
  movementStatus = widen(std::string(gatherPhaseName(cmd.phase)) + " | " +
                         cmd.status) +
                   L" F8 stops.";
  SetWindowTextW(movementLabel, movementStatus.c_str());
}
void startDps() {
  int i = selectedClient();
  if (armed || moving || !hotkeyReady || !movementWorkerReady() ||
      mapProfiles[selectedMap].id != 631 || i < 0 || i >= int(clients.size()))
    return;
  auto &client = *clients[i];
  client.poll();
  auto scan = nearbyHistory.live(GetTickCount64(), client.state);
  auto boss = marrowgar::boss(scan);
  std::string blocked;
  if (!client.state.valid)
    blocked = client.state.message;
  else if (!client.state.health)
    blocked = "Character is dead.";
  else if (!nav.route(client.state.position, client.state.position).complete)
    blocked = "Player position is outside the ICC ground mesh. Check the "
              "selected account/map or reset your position.";
  else if (!scan)
    blocked = "No fresh nearby scan. Wait a moment, then retry.";
  else if (!boss)
    blocked = "Marrowgar is not in the object scan. Move closer; export "
              "diagnostics if you are beside him.";
  else if (!boss->bossStateValid)
    blocked = "Marrowgar found, but aura/health/reach readings failed. Export "
              "diagnostics.";
  else if (!boss->health)
    blocked = "Marrowgar is dead. Reset the encounter first.";
  else if (marrowgar::distance(client.state.position, boss->position) > 40)
    blocked = "Marrowgar is " +
              std::to_string(int(
                  marrowgar::distance(client.state.position, boss->position))) +
              " yards away; move within 40 yards.";
  else if (std::abs(client.state.position.z - boss->position.z) > 3)
    blocked = "Player and Marrowgar are on different floors/heights. Return to "
              "the ground.";
  else if (!scan->encounterComplete)
    blocked =
        "Boss/flame scan incomplete. " +
        (scan->readIssues.empty() ? scan->message : scan->readIssues.front());
  if (!blocked.empty()) {
    stopMovement(L"DPS blocked: " + widen(blocked));
    MessageBoxW(mainWindow, widen(blocked).c_str(), L"DPS could not start",
                MB_OK | MB_ICONINFORMATION);
    return;
  }
  dpsMode = true;
  dpsSawCombat = false;
  dpsBossGuid = boss->guid;
  dpsPlan = {};
  dpsPlanTime = 0;
  movementPid = client.pid;
  movementGuid = client.state.guid;
  countdownUntil = GetTickCount64() + 5000;
  dpsHistoryGate.reset(GetTickCount64());
  dpsEscape.reset();
  armed = true;
  movementControls();
  movementStatus = L"DPS starts in 5s. Stand still for turn check. Select "
                   L"Marrowgar/use your rotation manually. F8 stops.";
  SetWindowTextW(movementLabel, movementStatus.c_str());
  log(movementStatus);
}
void dpsTick(WowClient &client, uint64_t now) {
  auto &state = client.state;
  auto scan = nearbyHistory.live(now, state);
  auto boss = marrowgar::boss(scan);
  auto error = marrowgar::observationError(scan, state, now);
  if (boss && boss->guid != dpsBossGuid) {
    stopMovement(L"Marrowgar identity changed; stopped.");
    return;
  }
  if (boss && boss->bossStateValid && !boss->health) {
    stopMovement(L"Marrowgar defeated; DPS movement stopped.");
    return;
  }
  bool combat = boss && boss->bossStateValid && (boss->unitFlags & 0x80000);
  if (dpsSawCombat && boss && boss->bossStateValid && !combat) {
    stopMovement(L"Marrowgar left combat; DPS movement stopped.");
    return;
  }
  if (combat)
    dpsSawCombat = true;
  auto hazards = marrowgar::Hazards(
      flameTrails.visible(now, std::max(uint64_t(5000), trailHistoryMs)), now);
  bool paused = !error.empty();
  // A brief partial scan keeps the existing flame history. Only loss of that
  // history or a long gap restarts the five-second observation window.
  bool historyReady = dpsHistoryGate.ready(now, scan != nullptr);
  if (paused) {
    dpsPlanTime = 0;
    dpsPlan = {};
  }
  if (!paused && !historyReady) {
    paused = true;
    error = "Rebuilding flame history after lost observations.";
  }
  auto walk = [&](Position a, Position b) {
    return nav.walkableSegment(a, b, Navigation::wallMargin);
  };
  bool wasEmergency = dpsEscape.active();
  if (!paused) {
    auto escape = dpsEscape.step(state, *boss, hazards, walk, now);
    if (escape.emergency) {
      dpsPlan = std::move(escape);
      dpsPlanTime = 0;
      dpsWaypoint = 1;
    } else {
      if (wasEmergency)
        dpsPlanTime = 0;
      bool danger = !hazards.pointClear(state.position, 4.25f);
      if (!dpsPlanTime || now - dpsPlanTime >= 200 ||
          dpsStorm != boss->boneStorm || danger) {
        commandIdle();
        dpsPlan = marrowgar::plan(state.position, *boss, hazards, walk);
        dpsPlanTime = now;
        dpsWaypoint = 1;
      }
    }
    dpsStorm = boss->boneStorm;
    route = {};
    route.points = dpsPlan.points;
    route.complete = !route.points.empty();
    if (!route.points.empty()) {
      start = state.position;
      goal = route.points.back();
    }
  }
  Position facingAhead{state.position.x + std::cos(state.facing),
                       state.position.y + std::sin(state.facing),
                       state.position.z};
  // Never chase an undefined bearing when the boss is almost on our centre.
  Position target =
      boss && marrowgar::distance(state.position, boss->position) > 2.f
          ? boss->position
          : facingAhead;
  bool hold = paused || dpsPlan.holding || dpsPlan.points.size() < 2;
  if (!hold) {
    auto &next = dpsWaypoint;
    while (next < dpsPlan.points.size() &&
           marrowgar::distance(state.position, dpsPlan.points[next]) < .7f)
      ++next;
    if (next == dpsPlan.points.size()) {
      hold = true;
      dpsPlanTime = 0;
    } else {
      target = dpsPlan.points[next];
      bool safe = dpsPlan.emergency
                      ? hazards.escapeSegment(state.position, target)
                      : hazards.segmentClear(state.position, target, true);
      if (!safe || !walk(state.position, target) ||
          !marrowgar::stormSegment(state.position, target, *boss)) {
        hold = true;
        dpsPlanTime = 0;
        target = facingAhead;
        error = "Path changed; releasing W and replanning.";
      }
    }
  }
  if (paused || (hold && dpsPlan.emergency))
    target = facingAhead;
  auto decision = dpsDriver.step(state, now, target, hold, dpsPlan.emergency);
  if (!decision.stopReason.empty()) {
    stopMovement(widen(decision.stopReason));
    return;
  }
  if (decision.forward) {
    Position ahead{state.position.x + 1.2f * std::cos(state.facing),
                   state.position.y + 1.2f * std::sin(state.facing),
                   state.position.z};
    bool safe = dpsPlan.emergency
                    ? hazards.escapeSegment(state.position, ahead)
                    : hazards.segmentClear(state.position, ahead, true);
    if (!safe || !walk(state.position, ahead) ||
        !marrowgar::stormSegment(state.position, ahead, *boss)) {
      decision.forward = false;
      dpsPlanTime = 0;
    }
  }
  int dx = 0;
  if (!backgroundWasd) {
    dx = mouseSteering.step(state.facing, decision.headingError,
                            decision.turn != 0, now);
    if (mouseSteering.blocksForward())
      decision.forward = false;
  }
  commandSteer(decision.forward, dx, state.facing, decision.headingError, now);
  movementStatus =
      widen(error.empty() ? dpsPlan.status : error) + L" F8 stops.";
  SetWindowTextW(movementLabel, movementStatus.c_str());
  if (now - lastMotionLog >= 500) {
    log(L"DPS " + movementStatus + L" scan_age_ms=" +
        std::to_wstring(scan ? now - scan->timeMs : 9999) + L" emergency=" +
        std::to_wstring(dpsPlan.emergency) + L" W=" +
        std::to_wstring(decision.forward) + L" dx=" + std::to_wstring(dx) +
        L" phase=" + (dpsStorm ? L"storm" : L"normal") + L" XYZ=" +
        std::to_wstring(state.position.x) + L"," +
        std::to_wstring(state.position.y));
    lastMotionLog = now;
  }
}
// Exclusive ownership of steering while dead. Never feed dead observations
// to normal combat, harvest or movement controllers.
void recoverGather(WowClient &client, uint64_t now) {
  const auto &s = client.state;
  auto show = [&](std::wstring message) {
    movementStatus = L"RECOVERY   |   F8 stops\r\n" + message;
    SetWindowTextW(movementLabel, movementStatus.c_str());
  };
  const int fault = currentFault();
  if (!moving || !followerStarted || !backgroundMouse ||
      IsDlgButtonChecked(mainWindow, REVIVE) != BST_CHECKED) {
    stopMovement(L"Stopped on death. Corpse run needs an active DLL route and Corpse run enabled.");
    return;
  }
  if (fault == 3) {
    stopMovement(L"Stopped with F8.");
    return;
  }
  if (fault == 1) {
    stopMovement(L"WoW window closed. Movement inputs released.");
    return;
  }
  if (!backgroundInput.attachedTo(movementPid) || (fault && fault != 5)) {
    std::wstring error;
    commandIdle();
    backgroundInput.heartbeat();
    if (!backgroundInput.begin(client, error) ||
        !backgroundInput.attachedTo(movementPid)) {
      if (!recovery.active || now - recovery.started > 20000)
        stopMovement(L"Recovery stopped. DLL bridge unavailable. " + error);
      else
        show(L"Reattaching DLL bridge");
      return;
    }
    harvestBridgeStarted = true;
    moveDiag.event(now, "recovery", "DLL bridge reattached");
    navigatorLog().write("recovery", "dll bridge reattached");
  }
  backgroundInput.heartbeat();
  int polled = RecoverIdle;
  if (lastRecoverCmd != RecoverNone && backgroundInput.recoverPoll(polled)) {
    lastRecoverResult = polled;
    const std::string line =
        std::string("dll ") + recoverDllCmdName(lastRecoverCmd) + " result " +
        recoverDllResultName(lastRecoverResult) + " " +
        narrow(backgroundInput.recoverDetail());
    moveDiag.event(now, "recovery", line);
    navigatorLog().write("recovery", line);
    log(widen(line));
    lastRecoverCmd = RecoverNone;
  }
  if (!s.valid || !s.ghostReadable || !s.mapIdValid) {
    commandIdle();
    if (!recovery.active || now - recovery.started > 600000)
      stopMovement(L"Recovery stopped. Character or map unavailable.");
    else
      show(L"Waiting for character data");
    return;
  }
  if (s.guid != movementGuid || s.mapId != mapProfiles[selectedMap].id ||
      (recovery.active && deathMap != s.mapId) || s.transportGuid) {
    stopMovement(L"Recovery stopped. Character, map or transport changed.");
    return;
  }
  if (!recovery.active) {
    if(s.ghost){
      auto saved=recovery_policy::Checkpoint::read(checkpointPath());
      if(!saved.matches(s.guid,client.pid,s.mapId,now)){
        stopMovement(L"No recent death location for this character and map. Revive manually.");
        return;
      }
      corpse=saved.position;
      recovery.active=recovery.released=true;
      recovery.started=now;
      moveDiag.event(now,"recovery","Resuming saved corpse route");
    } else {
      if(s.health) return;
      corpse=s.position;
      recovery_policy::Checkpoint saved{s.guid,now,client.pid,int(s.mapId),corpse};
      if(!saved.write(checkpointPath()))
        moveDiag.event(now,"recovery","Could not save corpse checkpoint to disk");
    }
    defense.reset(); heldForHeal=false; pendingKey=0;
    deathMap = s.mapId;
    commandIdle();
    motion.stop();
    gather.stop();
    gatherHasGoal = false;
    clearDllHarvestState();
    harvestStop.reset();
    invalidateFlightPlan();
    lastFlightCmd={};lastMotionCmd={};
    mouseSteering.reset(s.facing,backgroundProbe.gain(),true);
    patrolEscape = {};
    spiritPath.clear();
    nextPlan = lastProgress = 0;
    spiritRetry = 0; spiritExit = false;bestSpiritDistance=1e9f;
    moveDiag.event(now, "recovery", "Saved death position " + std::to_string(corpse.x) + "," +
                   std::to_string(corpse.y) + "," + std::to_string(corpse.z));
  }
  const float distance = gatherDistance3d(s.position, corpse);
  if((s.ghost && !recovery.released) || (recovery.released && !s.ghost && s.health && !recovery.living))
    moveDiag.resetPositionSample();
  auto action = recovery.tick(now, s.ghost, s.health > 0, distance);
  lastFlightCmd.aim=spiritIndex<spiritPath.size()?spiritPath[spiritIndex]:corpse;
  lastFlightCmd.dist3d=distance;
  lastFlightCmd.headingError=flightHeadingError(s.position,lastFlightCmd.aim,s.facing);
  lastMotionCmd.aim=lastFlightCmd.aim;
  lastMotionCmd.headingError=lastFlightCmd.headingError;
  recordMovementTick(now,s,action==CorpseRun::Walk?"CorpseWalk":"CorpseRecovery",false);
  if (action != CorpseRun::Walk) commandIdle();
  if (action == CorpseRun::Timeout) {
    stopMovement(L"Corpse run timed out. Check the DLL bridge and death position.");
    return;
  }
  if (action == CorpseRun::Resume) {
    recovery_policy::Checkpoint{}.write(checkpointPath());
    recovery = {};
    spiritPath.clear();
    mouseSteering.reset(s.facing, backgroundProbe.gain(), true);
    smoothFlight.reset(backgroundProbe.gain());
    outdoorGround.reset();
    outdoorUnstick.reset();
    liveReroute.reset(now, s.position);
    if (!gather.resumeAfterRevive(now, s.position)) {
      stopMovement(L"Revived. No closed route to rejoin.");
      return;
    }
    moveDiag.event(now, "recovery", "Alive, rejoining loop");
    show(L"Alive. Rejoining route");
    return;
  }
  if (action == CorpseRun::Release || action == CorpseRun::Retrieve) {
    const int cmd = action == CorpseRun::Release ? RecoverRelease : RecoverRetrieve;
    if (!backgroundInput.recoverPending() && lastRecoverCmd == RecoverNone) {
      int issued = RecoverIdle;
      lastRecoverCmd = cmd;
      backgroundInput.recoverCommand(cmd, issued);
      const std::string line =
          std::string("dll ") + recoverDllCmdName(cmd) + " requested";
      moveDiag.event(now, "recovery", line);
      navigatorLog().write("recovery", line);
      log(widen(line));
    }
  }
  if (action != CorpseRun::Walk) {
    std::wstring status = recovery.living ? L"Confirming revival"
                          : recovery.released ? L"Waiting for resurrection"
                                              : L"Waiting for release";
    if (lastRecoverResult != RecoverIdle)
      status += L"   |   DLL " + widen(recoverDllResultName(lastRecoverResult));
    show(status);
    return;
  }
  if(distance+4.f<bestSpiritDistance){bestSpiritDistance=distance;spiritRetry=0;}
  if (!lastProgress || gatherDistance3d(progressMark, s.position) > 2.f) {
    lastProgress = now;
    progressMark = s.position;
  }
  if (now - lastProgress > 60000) {
    stopMovement(L"Corpse run blocked for 60 seconds after alternate paths.");
    return;
  }
  if (now >= nextPlan) {
    commandIdle();
    nav.prepareCorridor(s.position, corpse);
    Position target = corpse;
    if (!nav.snapDestination(corpse.x, corpse.y, corpse.z, target)) target = corpse;
    auto path = nav.route(s.position, target);
    refreshHarvestHeartbeat();
    spiritPath.clear();
    spiritExit = false;
    moveDiag.route(now,"corpse",path);
    bool usable = recovery_policy::usable(path,corpse);
    // Retrieval only requires a safe endpoint inside the 15 yd server gate.
    // Rotate one candidate per retry so a cliff or cave does not pin every plan.
    if((!usable || now-lastProgress>=2500) && path.startSnap<=3.5f && now-lastProgress>=1500){
      const float angle=std::atan2(s.position.y-corpse.y,s.position.x-corpse.x)
                       + float(((now-lastProgress)/1500)%8)*2.399963f;
      Position edge;
      if(nav.pick(corpse.x+10.f*std::cos(angle),corpse.y+10.f*std::sin(angle),corpse.z,edge)
         && gatherDistance3d(edge,corpse)<14.f){
        auto approach=nav.route(s.position,edge);
        moveDiag.route(now,"corpse-radius",approach);
        refreshHarvestHeartbeat();
        if(recovery_policy::usable(approach,corpse)){
          path=std::move(approach);usable=true;
        }
      }
    }
    const auto stalled = now - lastProgress;
    if (!usable && recovery_policy::advances(path,s.position,corpse)) usable=true;
    if (stalled >= 3000 && spiritRetry<8 && path.startSnap<=3.5f &&
        path.message.find("Start is outside")==std::string::npos) {
      Position side = recovery_policy::side(s.position,corpse,spiritRetry++), ground{};
      if (nav.pick(side.x,side.y,side.z,ground) && std::abs(ground.z-s.position.z)<2.f) {
        auto exit = nav.route(s.position,ground);
        moveDiag.route(now,"corpse-exit",exit);
        refreshHarvestHeartbeat();
        if (recovery_policy::localExit(exit,s.position,ground)) {
          mouseSteering.reset(s.facing,backgroundProbe.gain(),true);
          spiritPath=std::move(exit.points);
          spiritExit=true;
        }
      }
    }
    if (!spiritExit && usable) spiritPath = std::move(path.points);
    moveDiag.event(now,"recovery",std::string(spiritExit?"side exit":usable?"walk":"no reachable endpoint") +
      " xyz="+std::to_string(s.position.x)+","+std::to_string(s.position.y)+","+std::to_string(s.position.z)+
      " remaining="+std::to_string(distance)+" stalled_ms="+std::to_string(stalled)+" "+path.message);
    if(spiritPath.empty() && terrain.enabled() && vmaps.loaded() &&
        stalled>=4000 && spiritRetry<4 && path.message.find("Start is outside")!=std::string::npos){
      // A short step back onto a known floor only. Check both body and head.
      Position anchor;
      const float turn=std::atan2(corpse.y-s.position.y,corpse.x-s.position.x)
                      + float(spiritRetry++)*1.57079633f;
      const auto here=s.position;
      if(nav.pick(here.x+4.5f*std::cos(turn),here.y+4.5f*std::sin(turn),here.z,anchor)
          && std::abs(anchor.z-here.z)<1.25f){
        bool clear=true;
        for(int i=0;i<=6&&clear;++i){
          float t=i/6.f;
          Position p{here.x+(anchor.x-here.x)*t,here.y+(anchor.y-here.y)*t,
                     here.z+(anchor.z-here.z)*t};
          auto ground=world.groundAt(p.x,p.y);
          clear=ground.state!=spatial::QueryState::Unknown && ground.terrain.known &&
                !ground.terrain.hole && std::abs(ground.terrain.z-p.z)<0.85f;
        }
        for(float h:{.55f,1.65f}){
          if(clear)clear=world.raycast({here.x,here.y,here.z+h},{anchor.x,anchor.y,anchor.z+h}).state
                  ==spatial::QueryState::Clear;
        }
        if(clear){
          auto onward=nav.route(anchor,target);
          moveDiag.route(now,"corpse-reentry",onward);
          refreshHarvestHeartbeat();
          if(recovery_policy::usable(onward,corpse)){
            spiritPath={anchor};spiritExit=true;
            moveDiag.event(now,"recovery","Short checked step to ground mesh");
          }
        }
      }
    }
    spiritIndex = 0;
    nextPlan = now + (spiritPath.empty() ? 1500 : stalled>=3000 ? 2500 : 3500);
    show(L"Planning walk to corpse");
    return;
  }
  while (spiritIndex < spiritPath.size() &&
         gatherHorizontal(s.position, spiritPath[spiritIndex]) < 1.8f)
    ++spiritIndex;
  if (spiritIndex == spiritPath.size()) {
    commandIdle();
    if (!spiritPath.empty()) {
      nextPlan = now + (spiritExit ? 100 : 750);
      spiritPath.clear();
    }
    show(L"Waiting for a walkable path");
    return;
  }
  const float angle = flightHeadingError(s.position, spiritPath[spiritIndex], s.facing);
  const int dx = mouseSteering.step(s.facing, angle, std::abs(angle) > .04f, now);
  commandSteer(std::abs(angle) < .55f && !mouseSteering.blocksForward(),
               dx, s.facing, angle, now);
  show(L"Walking to corpse   |   " + std::to_wstring(int(distance)) + L" yd");
}
void movementTick() {
  if (!armed && !moving) {
    movementActive = false;
    return;
  }
  movementActive = true;
  noteUiProgress();
  ULONGLONG now = GetTickCount64();
  moveDiag.heartbeat(now);
  if (emergencyStopRequested(GetAsyncKeyState(VK_F8) & 0x8000, false)) {
    stopMovement(L"Stopped with F8.");
    return;
  }
  if (armed && now < countdownUntil) {
    if (gatherMode) {
      if (auto *client = movementClient()) {
        if (harvestViaDll)
          ensureHarvestBridge(*client, now);
      }
      refreshHarvestHeartbeat();
    }
    return;
  }
  auto *client = movementClient();
  if (!client) {
    stopMovement(L"Movement client is unavailable.");
    return;
  }
  // Focus changes never stop a run. Stop and F8 are the user exits.
  client->poll();
  if (gatherMode || backgroundMouse)
    refreshHarvestHeartbeat();
  if (gatherMode) {
    const bool iconic=backgroundInput.minimized(client->pid) ||
        (armed && IsIconic(gameOverlay.findWindow(client->pid)));
    const bool first=!focusPause.since;
    const auto pause=focusPause.update(now,iconic);
    if(pause==recovery_policy::FocusPause::Hold){
      if(moving) commandIdle();
      if(first){
        moveDiag.event(now,"focus","Client minimized");
        SetWindowTextW(movementLabel,L"WoW minimized. Restore its window to resume the route. F8 stops.");
      }
      return;
    }
    if(pause==recovery_policy::FocusPause::Resume){
      if((!client->state.valid || (!client->state.movementValid &&
          client->state.health && !client->state.ghost)) && now-focusPause.until<2500){
        if(moving) commandIdle();
        return;
      }
      if(!client->state.valid || client->state.guid!=movementGuid){
        stopMovement(L"Selected character unavailable after window switch.");
        return;
      }
      if(moving && backgroundMouse &&
          (!backgroundInput.attachedTo(movementPid) || currentFault()==1)){
        std::wstring why;
        if(currentFault()==3){stopMovement(L"Stopped with F8.");return;}
        if(!backgroundInput.begin(*client,why)){
          stopMovement(L"Could not restore DLL control after window switch. "+why);
          return;
        }
        harvestBridgeStarted=true;
      }
      now=GetTickCount64();
      const auto elapsed=now-focusPause.since;
      if(moving){
        gather.resumeInput(elapsed);
        motion.noteFocusChange(now);
        mouseSteering.reset(client->state.facing,backgroundProbe.gain(),true);
        smoothFlight.reset(backgroundProbe.gain());
        if(!followerStarted){
          backgroundProbe.begin(client->state,now);
          warmupPosition=client->state.position;
        }
        invalidateFlightPlan();
        approachProgress={};forwardStall={};patrolEscape={};lastFlightCmd={};
        if(recovery.active){
          if(lastProgress) lastProgress+=elapsed;
          recovery.started+=elapsed;
          if(recovery.arrived) recovery.arrived+=elapsed;
          nextPlan=0;
        }
      }
      focusPause.resumed();
      moveDiag.event(now,"focus","Window restored. Steering reset after "+std::to_string(elapsed)+" ms");
    }
    if (moving && followerStarted && (recovery.active || (client->state.valid && (!client->state.health || client->state.ghost)))) {
      recoverGather(*client, now);
      return;
    }
    if (smoothMode() && (!client->state.valid ||
        (!client->state.movementValid && client->state.health && !client->state.ghost))) {
      stopMovement(L"DLL steering stopped. Position or pitch unavailable.");
      return;
    }
    if (!client->state.valid) {
      gatherTick(*client, now);
      return;
    }
    if (client->state.guid != movementGuid) {
      stopMovement(L"Stopped: selected WoW client is no longer available.");
      return;
    }
  } else if (!client->state.valid || !client->state.health ||
             client->state.guid != movementGuid) {
    stopMovement(L"Stopped: " + widen(client->state.message) +
                 L" (check character/health).");
    return;
  }
  if (armed) {
    start = client->state.position;
    if (!dpsMode && !gatherMode) {
      fillCoordinates();
      plan();
    }
    const float limit = movementDistanceLimit(mapProfiles[selectedMap].id,
                                              nav.indexedTileCount());
    if (!dpsMode && !gatherMode && (!route.complete || route.distance > limit)) {
      stopMovement(L"Stopped: no complete route within " +
                   std::to_wstring(int(limit)) +
                   L" yards from the current position.");
      return;
    }
    std::wstring inputError;
    backgroundMouse = true;
    backgroundWasd = false;
    foregroundFlight = false;
    if (!backgroundInputReady || !backgroundInput.begin(*client, inputError)) {
      stopMovement(L"DLL control could not start. " + inputError);
      return;
    }
    backgroundProbe.begin(client->state, GetTickCount64());
    harvestBridgeStarted = backgroundInput.attachedTo(client->pid);
    clearDllHarvestState();
    harvestStop.reset();
    harvestStopSampleAt = 0;
    harvestViaDll = gatherMode && dllHarvestChecked();
    if (gatherMode && harvestViaDll) {
      ensureHarvestBridge(*client, GetTickCount64());
      SetWindowTextW(movementLabel, harvestAttachDiag.c_str());
    } else {
      harvestAttachDiag = L"dll harvest off";
    }
    now = GetTickCount64();
    mouseWarmupUntil = now + 250;
    warmupPosition = client->state.position;
    lastMotionLog = 0;
    followerStarted = false;
    lastGroundCheck = now;
    armed = false;
    moving = true;
    log(widen(movementModeName()) + L" started for PID " + std::to_wstring(movementPid));
    if(gatherMode && client->state.ghostReadable && client->state.health && !client->state.ghost &&
       recovery_policy::Checkpoint::read(checkpointPath()).character==movementGuid)
      recovery_policy::Checkpoint{}.write(checkpointPath());
  }
  if(gatherMode && !followerStarted && client->state.valid &&
      (!client->state.health || client->state.ghost)){
    // A dead character cannot perform the normal live steering probe.
    if(!gather.start(now,client->state.position)){
      stopMovement(L"Corpse run needs a closed patrol route.");return;
    }
    followerStarted=true;
    recoverGather(*client,now);
    return;
  }
  int fault = currentFault();
  if (smoothMode()) {
    if (fault == 5)
      fault = 0;
    if (fault || !backgroundInput.attachedTo(movementPid)) {
      if (fault == 3)
        stopMovement(L"Stopped with F8.");
      else if (fault == 2)
        stopMovement(L"Steering watchdog timed out. Movement inputs released.");
      else if (fault == 1)
        stopMovement(L"WoW window closed. Movement inputs released.");
      else
        stopMovement(L"Steering or harvest bridge unavailable. Fault " +
                     std::to_wstring(fault));
      return;
    }
  }
  if (fault) {
    const bool f8 = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
    if (f8 || fault == 3) {
      stopMovement(L"Stopped with F8.");
      return;
    }
    if (gatherMode) {
      // Gathering keeps running through manual keyboard/mouse use, focus
      // changes, watchdog blips, and PostMessage retries. F8, Stop, a closed
      // WoW process, and character death remain the stop conditions.
      if (fault == 1 && !wasdInput.resume()) {
        stopMovement(L"Movement client is unavailable.");
        return;
      }
      if (fault != 1)
        wasdInput.resume();
    } else if (backgroundWasd) {
      const wchar_t *reasons[] = {
          L"",
          L"Background WASD WoW window closed, minimized, or unresponsive.",
          L"Background WASD input watchdog timed out.",
          L"Stopped with F8.",
          L"Background WASD PostMessage failed. Export diagnostics."};
      stopMovement(reasons[std::min(fault, 4)]);
      return;
    } else if (backgroundMouse) {
      const wchar_t *reasons[] = {
          L"",
          L"Background WoW window closed, minimized, or unresponsive.",
          L"Background input watchdog timed out.",
          L"Stopped with F8.",
          L"Background input bridge failed. Check privilege levels and "
          L"export diagnostics.",
          L"Background test stopped because WoW became foreground. Leave "
          L"Navigator in front."};
      stopMovement(reasons[std::min(fault, 5)]);
      return;
    } else {
      const wchar_t *reasons[] = {
          L"",
          L"WoW lost focus.",
          L"Movement update watchdog timed out.",
          L"F8 was pressed.",
          L"Windows rejected keyboard input. Check both apps run at the same "
          L"privilege level.",
          L"Manual keyboard or mouse input interrupted movement."};
      stopMovement(L"Stopped: " + std::wstring(reasons[std::min(fault, 5)]));
      return;
    }
  }
  if (now < mouseWarmupUntil) {
    refreshHarvestHeartbeat();
    commandIdle();
    return;
  }
  if (smoothMode() && !followerStarted) {
    auto probe = backgroundProbe.step(client->state, now);
    if (foregroundFlight)
      keyboard.command(false, probe.dx);
    else
      backgroundInput.command(false, probe.dx);
    if (probe.dx || !probe.error.empty() || probe.passed) {
      log(L"Mouse probe dx=" + std::to_wstring(probe.dx) + L" facing=" +
          std::to_wstring(client->state.facing) + L" passed=" +
          std::to_wstring(probe.passed));
      log(backgroundInput.diagnostics());
    }
    if (!probe.error.empty()) {
      log(widen(probe.error) + L" Continuing DLL control with the default gain.");
      backgroundProbe.begin(client->state, now);
    }
    if (!probe.passed && probe.error.empty()) {
      movementStatus = L"Calibrating mouse-look in both directions. W "
                       L"is held off. Leave your mouse still; F8 stops.";
      SetWindowTextW(movementLabel, movementStatus.c_str());
      return;
    }
    log(L"Turn response observed. Starting route and checking "
        L"forward progress.");
    refreshHarvestHeartbeat();
  }
  if (!followerStarted) {
    if (RouteFollower::horizontal(client->state.position, warmupPosition) >
            0.4f ||
        std::abs(client->state.position.z - warmupPosition.z) > 0.5f) {
      stopMovement(L"Character was moving before control began. Stop autorun, "
                   L"stand still, then retry.");
      return;
    }
    if (dpsMode)
      dpsDriver.begin(client->state, now);
    else if (gatherMode) {
      refreshHarvestHeartbeat();
      if (flyingRoute) {
        gather.setFlyingRoute(true);
        gather.setLoop(patrol);
        if (!gather.start(now, client->state.position)) {
          stopMovement(L"Flying patrol loop is missing.");
          return;
        }
        refreshHarvestHeartbeat();
        moveDiag.event(now, "state", "gather started on flying loop");
      } else {
        if (!routedPatrol.complete)
          routedPatrol = planRoutedPatrol(nav, patrol);
        refreshHarvestHeartbeat();
        if (!routedPatrol.complete ||
            !gather.start(now, client->state.position)) {
          stopMovement(L"Closed routed patrol loop is missing.");
          return;
        }
        gather.setLoop(routedPatrol.routed);
        moveDiag.event(now, "state", "gather started on routed loop");
      }
    } else {
      motion.begin(route.points, client->state, now);
      motion.setOutdoor(outdoorLiveReroute());
      motion.setKeyboardTurns(backgroundWasd);
      liveReroute.reset(now, client->state.position);
    }
    mouseSteering.reset(client->state.facing,
                        smoothMode() ? backgroundProbe.gain() : 0.006f,
                        smoothMode());
    if (smoothMode())
      smoothFlight.reset(backgroundProbe.gain());
    wasdSteering.reset(client->state.facing, now);
    outdoorGround.reset();
    outdoorUnstick.reset();
    followerStarted = true;
  }
  if (now - lastGroundCheck >= 250 &&
      !(gatherMode && flyingRoute &&
        (client->state.flying || client->state.mounted))) {
    auto position = client->state.position;
    refreshWasdHeartbeat();
    nav.prepare(position, 900.f);
    refreshWasdHeartbeat();
    const bool grounded = nav.onGround(position);
    Position safePos{};
    const bool snapped =
        !grounded && outdoorLiveReroute() &&
        nav.snapDestination(position.x, position.y, position.z, safePos);
    const auto ground = outdoorGround.check(outdoorLiveReroute(), grounded,
                                            snapped, now);
    if (ground == OutdoorGroundRecovery::Stop) {
      if (gatherMode) {
        outdoorUnstick.kick(now);
        if (gatherHasGoal)
          applyLiveRoute(*client, gatherGoal, now, motion.active());
        else
          gather.abandonAndAdvance(
              now, "Off-mesh gather position; advancing the patrol loop.");
      } else {
        stopMovement(
            L"Stopped: live position is outside the selected ground mesh.");
        return;
      }
    }
    if (ground == OutdoorGroundRecovery::Recover && !dpsMode) {
      if (gatherMode) {
        if (gatherHasGoal)
          applyLiveRoute(*client, gatherGoal, now, motion.active());
      } else {
        applyLiveRoute(*client, goal, now, motion.active());
      }
    }
    lastGroundCheck = now;
  }
  if (dpsMode) {
    nearbyTick(); // Collect a completed scan before making this tick's
                  // decision.
    dpsTick(*client, now);
    return;
  }
  if (gatherMode) {
    if (backgroundWasd) {
      static bool wasdLoggedUnfocused = false;
      const bool focused = ForegroundInput::foregroundIs(movementPid);
      if (!focused && !wasdLoggedUnfocused) {
        wasdLoggedUnfocused = true;
        wasdInput.reassertHeld();
        motion.noteFocusChange(now);
        log(L"WoW is unfocused. Background WASD and DLL harvest keep running.");
        moveDiag.event(now, "focus",
                       "WoW unfocused; reasserted held keys; Background WASD "
                       "and DLL harvest continue");
      } else if (focused && wasdLoggedUnfocused) {
        wasdLoggedUnfocused = false;
        wasdInput.reassertHeld();
        motion.noteFocusChange(now);
        log(L"WoW regained focus. Background WASD and DLL harvest continue.");
        moveDiag.event(now, "focus",
                       "WoW focused; reasserted held keys; Background WASD and "
                       "DLL harvest continue");
      }
    } else if (!unfocusedMovement()) {
      const bool focused = ForegroundInput::foregroundIs(movementPid);
      if (!focused && !gatherPostSteer) {
        keyboard.releaseHeld();
        std::wstring switchError;
        if (wasdInput.begin(*client, switchError)) {
          gatherPostSteer = true;
          motion.setKeyboardTurns(true);
          log(L"WoW lost focus. Released mouse and keys, switched gather "
              L"steering to PostMessage WASD. DLL harvest stays attached.");
          moveDiag.event(now, "focus",
                         "lost focus; released mouse/keys; switched to "
                         "PostMessage WASD");
        } else {
          log(L"WoW lost focus. Released mouse and keys. PostMessage switch "
              L"failed: " +
              switchError);
          moveDiag.event(now, "focus",
                         "lost focus; released mouse/keys; movement paused");
        }
      } else if (focused && gatherPostSteer) {
        wasdInput.command(false, false, false);
        wasdInput.stop();
        if (keyboard.begin(movementPid)) {
          gatherPostSteer = false;
          motion.setKeyboardTurns(false);
          log(L"WoW regained focus. Switched gather steering back to mouse.");
          moveDiag.event(now, "focus",
                         "regained focus; switched back to mouse steering");
        } else {
          std::wstring stayError;
          wasdInput.begin(*client, stayError);
          log(L"WoW regained focus, but mouse steering could not restart. "
              L"Staying on PostMessage WASD.");
          moveDiag.event(now, "focus",
                         "regained focus; mouse restart failed; staying on "
                         "PostMessage WASD");
        }
      } else if (!focused && gatherPostSteer) {
        wasdInput.heartbeat();
      }
    }
    gatherTick(*client, now);
    return;
  }
  refreshMobThreats(now);
  if (maybeReplanForMobs(*client, goal, now) && !moving)
    return;
  if (outdoorLiveReroute() &&
      liveReroute.shouldPeriodicReplan(
          now, motion.distanceToRoute(client->state.position),
          motion.forwarding())) {
    if (!applyLiveRoute(*client, goal, now, true) && !moving)
      return;
  }
  bool forward = false;
  float headingError = 0;
  int turn = 0;
  std::wstring stopReason;
  if (!driveMotion(*client, goal, now, forward, headingError, turn,
                   stopReason)) {
    if (moving && outdoorLiveReroute() && unreachableSince &&
        now - unreachableSince < 45000)
      return;
    if (moving)
      stopMovement(stopReason.empty()
                       ? L"Stopped: live replan could not recover."
                       : L"Stopped: " + stopReason);
    return;
  }
  if (stopReason == L"arrived") {
    stopMovement(unfocusedMovement()
                     ? L"Arrived. Movement key releases requested."
                     : L"Arrived. Movement keys released.");
    return;
  }
  int mousePixels = 0;
  if (!backgroundWasd) {
    mousePixels = mouseSteering.step(client->state.facing, headingError,
                                     turn != 0, now);
    if (mouseSteering.blocksForward())
      forward = false;
  }
  if (!outdoorLiveReroute() && forward) {
    const auto p = client->state.position;
    Position ahead{p.x + 1.1f * std::cos(client->state.facing),
                   p.y + 1.1f * std::sin(client->state.facing), p.z};
    if (!nav.walkableSegment(p, ahead) &&
        forwardGuard.shouldStop(true, headingError, false)) {
      stopMovement(L"Stopped: a mesh boundary is directly ahead. Recalculate "
                   L"the route.");
      return;
    }
  }
  commandSteer(forward, mousePixels, client->state.facing, headingError, now);
  recordMovementTick(now, client->state, "navigating", false);
  if (now - lastMotionLog >= 500) {
    std::wostringstream trace;
    trace << L"Move PID " << movementPid << L" XYZ " << client->state.position.x
          << L"," << client->state.position.y << L","
          << client->state.position.z << L" facing=" << client->state.facing
          << L" error=" << headingError << L" mouse_dx=" << mousePixels
          << L" W=" << forward << L" background_mouse=" << backgroundMouse
          << L" background_wasd=" << backgroundWasd;
    log(trace.str());
    lastMotionLog = now;
  }
  movementStatus =
      L"Moving: waypoint " + std::to_wstring(motion.waypoint() + 1) + L" / " +
      std::to_wstring(route.points.size()) +
      (backgroundWasd ? L". Background WASD (PostMessage); F8 stops."
                      : backgroundMouse
                            ? L". Background native W + mouse test; F8 stops."
                            : L". F8 stops. Keep WoW focused.");
  SetWindowTextW(movementLabel, movementStatus.c_str());
}
void attach() {
  int sel = static_cast<int>(SendMessageW(processCombo, CB_GETCURSEL, 0, 0));
  if (sel < 0 || sel >= static_cast<int>(choices.size()))
    return;
  if (clients.size() >= 10) {
    attachStatus = L"Ten clients are already attached.";
  } else {
    DWORD pid = choices[sel].pid;
    if (std::any_of(clients.begin(), clients.end(),
                    [&](const auto &c) { return c->pid == pid; })) {
      attachStatus = L"That client is already attached.";
    } else {
      auto c = std::make_unique<WowClient>();
      std::wstring error;
      if (c->attach(pid, error)) {
        clients.push_back(std::move(c));
        attachStatus = L"Attached. Manage clients in Log.";
        updateRoster();
        SendMessageW(roster, LB_SETCURSEL, clients.size() - 1, 0);
      } else
        attachStatus = error;
    }
  }
  log(attachStatus);
  SetWindowTextW(statusLabel, attachStatus.c_str());
}
void detach() {
  int i = selectedClient();
  if (i >= 0 && i < static_cast<int>(clients.size())) {
    clients.erase(clients.begin() + i);
    updateRoster();
    attachStatus = L"Selected client detached.";
    SetWindowTextW(statusLabel, attachStatus.c_str());
  }
}
void capture(bool end) {
  int i = selectedClient();
  if (i < 0 || i >= static_cast<int>(clients.size()))
    return;
  clients[i]->poll();
  if (!clients[i]->state.valid)
    return;
  if (end) {
    goal = clients[i]->state.position;
    capturedEnd = true;
    if (!capturedStart)
      start = goal;
  } else {
    start = clients[i]->state.position;
    capturedStart = true;
    if (!capturedEnd)
      goal = start;
  }
  fillCoordinates();
  route = {};
  frameRoute();
  routeStatus = L"Position captured for " +
                widen(mapProfiles[selectedMap].name) +
                L". Click the map or capture the other endpoint, then "
                L"Calculate route. Map selection is manual.";
  showRouteStatus();
  movementControls();
}
void exportReport() {
  SYSTEMTIME st{};
  GetLocalTime(&st);
  wchar_t file[MAX_PATH]{};
  swprintf(file, MAX_PATH, L"ICC_Navigator_diag_%04d%02d%02d_%02d%02d%02d.json",
           st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
  OPENFILENAMEW of{};
  of.lStructSize = sizeof(of);
  of.hwndOwner = mainWindow;
  of.lpstrFilter = L"JSON report\0*.json\0\0";
  of.lpstrFile = file;
  of.nMaxFile = MAX_PATH;
  of.lpstrDefExt = L"json";
  of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
  if (!GetSaveFileNameW(&of))
    return;
  std::ofstream f(fs::path(file), std::ios::binary);
  if (!f) {
    MessageBoxW(mainWindow, L"Could not write the selected file.", L"Export",
                MB_ICONERROR);
    return;
  }
  f << "{\n";
  f << "\"combat_trace\":"; defenseTrace().exportTo(f); f << ",\n";
  if(!previousMovement.empty()) f<<"\"previous_movement\":"<<previousMovement<<",\n";
  moveDiag.writeSummary(f, kNavigatorVersion, ICC_NAVIGATOR_GIT_SHA,
                        movementModeName(), narrow(movementStatus));
  f << ",\n  \"build\": \"ICC Navigator " << kNavigatorVersion
    << "\",\n  \"git_sha\": \"" << ICC_NAVIGATOR_GIT_SHA << "\",\n  \"mode\": \""
    << movementModeName() << "\",\n  \"background_input\": \""
    << escape(narrow(!(armed || moving ? smoothMode() : lastSmooth) ? wasdInput.diagnostics()
                                    : backgroundInput.diagnostics()))
    << "\",\n  \"movement_status\": \"" << escape(narrow(movementStatus))
    << "\",\n  \"ingame_path\": " << (ingamePathEnabled ? "true" : "false")
    << ",\n  \"ingame_path_diag\": \""
    << escape(narrow(backgroundInput.pathDiagnostics()))
    << "\",\n  \"overlay_enabled\": " << (overlayEnabled ? "true" : "false")
    << ",\n  \"overlay_active\": "
    << ((overlayEnabled || (ingamePathEnabled && backgroundInput.attached() &&
                            !backgroundInput.pathHookActive())) &&
                !(ingamePathEnabled && backgroundInput.pathHookActive())
            ? "true"
            : "false")
    << ",\n  \"overlay_status\": \"" << escape(gameOverlay.status)
    << "\",\n  \"overlay_window_lookup\": \""
    << escape(gameOverlay.windowDiagnostics)
    << "\",\n  \"camera_valid\": "
    << (gameOverlay.camera.valid ? "true" : "false") << ",\n  \"camera_fov\": "
    << (gameOverlay.camera.valid ? gameOverlay.camera.fov : 0)
    << ",\n  \"camera_aspect\": "
    << (gameOverlay.camera.valid ? gameOverlay.camera.aspect : 0)
    << ",\n  \"gather_camera_valid\": "
    << (gatherCameraValid ? "true" : "false") << ",\n  \"gather_camera_pos\": ["
    << gatherCameraPos.x << ',' << gatherCameraPos.y << ',' << gatherCameraPos.z
    << "],\n  \"gather_camera_fov\": " << gatherCameraFov
    << ",\n  \"gather_click_projected\": "
    << (gatherClickProjected ? "true" : "false")
    << ",\n  \"gather_click_screen\": [" << gatherClickX << ',' << gatherClickY
    << "],\n  \"gather_click_attempt\": " << gatherClickAttempt
    << ",\n  \"gather_click\": \"" << escape(narrow(gatherClickDiag)) << '"'
    << ",\n  \"harvest_via_dll\": " << (harvestViaDll ? "true" : "false")
    << ",\n  \"harvest_dll_result\": \""
    << harvestDllResultName(dllHarvestResult) << '"'
    << ",\n  \"harvest_dll_detail\": \""
    << escape(narrow(backgroundInput.harvestDetail())) << '"'
    << ",\n  \"harvest_attach\": \"" << escape(narrow(harvestAttachDiag)) << '"'
    << ",\n  \"harvest_stop\": \"" << escape(harvestStopDiag) << '"'
    << ",\n  \"tiles\": " << nav.tileCount()
    << ",\n  \"selected_map_id\": " << mapProfiles[selectedMap].id
    << ",\n  \"selected_map_name\": \"" << mapProfiles[selectedMap].name
    << "\",\n  \"map_selection\": \"manual\",\n"
    << "  \"indexed_tiles\": " << nav.indexedTileCount() << ",\n"
    << "  \"lazy_tiles\": " << (nav.lazy() ? "true" : "false") << ",\n"
    << "  \"start_world_xyz\": [" << start.x << ',' << start.y << ',' << start.z
    << "],\n"
    << "  \"goal_world_xyz\": [" << goal.x << ',' << goal.y << ',' << goal.z
    << "],\n"
    << "  \"clients\": [";
  for (size_t i = 0; i < clients.size(); ++i) {
    auto &c = *clients[i];
    if (i)
      f << ',';
    f << "\n    {\"pid\":" << c.pid << ",\"character\":\""
      << escape(narrow(c.name))
      << "\",\"valid\":" << (c.state.valid ? "true" : "false")
      << ",\"status\":\"" << escape(c.state.message) << "\""
      << ",\"transport_guid\":\"" << c.state.transportGuid << "\"";
    if (c.state.valid)
      f << ",\"position\":[" << c.state.position.x << ',' << c.state.position.y
        << ',' << c.state.position.z << "],\"health\":" << c.state.health
        << ",\"max_health\":" << c.state.maxHealth
        << ",\"facing_radians\":" << c.state.facing;
    f << '}';
  }
  f << "\n  ],\n  \"route_complete\": " << (route.complete ? "true" : "false")
    << ",\n  \"route_status\": \"" << escape(narrow(routeStatus))
    << "\",\n  \"waypoints_world_xyz\": [";
  for (size_t i = 0; i < route.points.size(); ++i) {
    if (i)
      f << ',';
    auto p = route.points[i];
    f << '[' << p.x << ',' << p.y << ',' << p.z << ']';
  }
  f << "],\n";
  moveDiag.writeTicks(f);
  f << ",\n";
  moveDiag.writeHarvestWindows(f);
  f << ",\n";
  moveDiag.writeEvents(f);
  f << ",\n";
  moveDiag.writeRoutes(f);
  f << ",\n  \"events\": [";
  for (size_t i = 0; i < logLines.size(); ++i) {
    if (i)
      f << ',';
    f << '"' << escape(narrow(logLines[i])) << '"';
  }
  f << "],\n  \"nearby_capture\": {\"source_pid\":" << nearbyPid
    << ",\"capture_end_ms\":" << GetTickCount64()
    << ",\"trail_history_ms\":" << trailHistoryMs
    << ",\"note\":\"NPC emitters are observed. Trails are inferred history, "
       "not confirmed damage areas or lifetimes. DPS avoidance uses estimates. "
       "Dynamic objects have metadata only.\",\"frames\":[";
  for (size_t i = 0; i < nearbyHistory.frames.size(); ++i) {
    if (i)
      f << ',';
    writeNearbyJson(f, nearbyHistory.frames[i]);
  }
  f << "],\"estimated_trail_segments\":[";
  auto trailSegments = flameTrails.visible(GetTickCount64(), trailHistoryMs);
  for (size_t i = 0; i < trailSegments.size(); ++i) {
    if (i)
      f << ',';
    const auto &s = trailSegments[i];
    f << "{\"emitter_guid\":\"" << s.emitter << "\",\"from_ms\":" << s.fromMs
      << ",\"to_ms\":" << s.toMs << ",\"from\":[" << s.from.x << ',' << s.from.y
      << ',' << s.from.z << "],\"to\":[" << s.to.x << ',' << s.to.y << ','
      << s.to.z << "]}";
  }
  f << "]}\n}\n";
  f.close();
  if (!f) {
    MessageBoxW(mainWindow, L"The report could not be fully written.",
                L"Export", MB_ICONERROR);
    return;
  }
  MessageBoxW(mainWindow,
              L"Diagnostic report saved. It includes character names, "
              L"positions, route results and the recent nearby-object capture.",
              L"Export", MB_OK);
}
void textAt(HDC dc, int x, int y, const std::wstring &s, COLORREF c,
            HFONT f = nullptr) {
  SetTextColor(dc, c);
  SetBkMode(dc, TRANSPARENT);
  auto old = SelectObject(dc, f ? f : font);
  TextOutW(dc, D(x), D(y), s.c_str(), s.size());
  SelectObject(dc, old);
}
void placeDestinationFromClick(HWND h, int sx, int sy) {
  if (armed || moving || !nav.mesh())
    return;
  if (drawingLoop) {
    RECT rc;
    GetClientRect(h, &rc);
    MapView view{centerX, centerY, floorZ, viewSpan};
    Position click = screenToWorld(view, sx, sy, rc.right, rc.bottom);
    nav.prepare(click, 900.f);
    Position hit;
    float preferZ = floorZ;
    int selected = selectedClient();
    if (selected >= 0 && selected < static_cast<int>(clients.size())) {
      clients[selected]->poll();
      if (clients[selected]->state.valid)
        preferZ = clients[selected]->state.position.z;
    }
    if (!nav.snapDestination(click.x, click.y, preferZ, hit) &&
        !nav.snapNear({click.x, click.y, preferZ}, 10.f, 15.f, hit)) {
      routeStatus = L"No walkable ground at that click. Zoom in and click the mesh.";
      showRouteStatus();
      return;
    }
    const float moved = std::hypot(hit.x - click.x, hit.y - click.y);
    if (moved > 0.4f) {
      std::wostringstream note;
      note << L"point " << (patrol.points().size() + 1) << L" moved " << moved
           << L" yd";
      routeStatus = note.str();
    }
    floorZ = hit.z;
    patrol.add(hit);
    gather.setLoop(patrol);
    routeStatus = L"Patrol waypoint added. Click more points to close the loop, "
                  L"then Start gathering.";
    showRouteStatus();
    movementControls();
    return;
  }
  RECT rc;
  GetClientRect(h, &rc);
  MapView view{centerX, centerY, floorZ, viewSpan};
  Position click = screenToWorld(view, sx, sy, rc.right, rc.bottom);
  nav.prepare(click, 900.f);
  Position hit;
  float preferZ = floorZ;
  int preview = selectedClient();
  if (preview >= 0 && preview < static_cast<int>(clients.size())) {
    clients[preview]->poll();
    if (clients[preview]->state.valid)
      preferZ = clients[preview]->state.position.z;
  }
  if (!nav.snapDestination(click.x, click.y, preferZ, hit)) {
    routeStatus = L"No walkable ground at that click. Zoom in and click the mesh.";
    showRouteStatus();
    return;
  }
  floorZ = hit.z;
  int i = selectedClient();
  if (i >= 0 && i < static_cast<int>(clients.size())) {
    clients[i]->poll();
    if (clients[i]->state.valid) {
      start = clients[i]->state.position;
      capturedStart = true;
      nav.prepare(start, 900.f);
    }
  }
  goal = hit;
  capturedEnd = true;
  nav.prepare(goal, 900.f);
  nav.prepareCorridor(start, goal);
  fillCoordinates();
  plan();
  routeStatus = route.complete
                    ? L"Destination marker placed. Path is from the live "
                      L"player when a character is attached. Start move to walk."
                    : routeStatus;
  showRouteStatus();
  movementControls();
}
LRESULT CALLBACK canvasProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_ERASEBKGND)
    return 1;
  if (msg == WM_LBUTTONUP) {
    RECT client;
    GetClientRect(h,&client);
    RECT bar=zoomBar(client);
    POINT mouse{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (PtInRect(&bar,mouse)) {
      if (mouse.x < bar.left+D(38) || mouse.x >= bar.right-D(38))
        SendMessageW(mainWindow, WM_COMMAND, mouse.x < bar.left+D(38) ? ZOOM_OUT : ZOOM_IN, 0);
      return 0;
    }
    placeDestinationFromClick(h, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
    return 0;
  }
  if (msg == WM_RBUTTONDOWN) {
    canvasPanning = true;
    canvasPanFrom = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    SetCapture(h);
    return 0;
  }
  if (msg == WM_MOUSEMOVE && canvasPanning) {
    POINT now{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    RECT rc;
    GetClientRect(h, &rc);
    MapView view{centerX, centerY, floorZ, viewSpan};
    panMapView(view, now.x - canvasPanFrom.x, now.y - canvasPanFrom.y, rc.right,
               rc.bottom);
    centerX = view.centerX;
    centerY = view.centerY;
    canvasPanFrom = now;
    InvalidateRect(h, nullptr, FALSE);
    return 0;
  }
  if (msg == WM_RBUTTONUP || msg == WM_CAPTURECHANGED) {
    canvasPanning = false;
    if (GetCapture() == h)
      ReleaseCapture();
    return 0;
  }
  if (msg == WM_MOUSEWHEEL) {
    int delta = GET_WHEEL_DELTA_WPARAM(wp);
    viewSpan = std::clamp(viewSpan * (delta > 0 ? 1 / 1.2 : 1.2), 30.0, 10000.0);
    InvalidateRect(h, nullptr, FALSE);
    return 0;
  }
  if (msg != WM_PAINT)
    return DefWindowProcW(h, msg, wp, lp);
  PAINTSTRUCT ps;
  HDC screen = BeginPaint(h, &ps);
  RECT rc;
  GetClientRect(h, &rc);
  if (IsIconic(mainWindow) || rc.right <= 0 || rc.bottom <= 0) {
    EndPaint(h, &ps);
    return 0;
  }
  HDC dc = mapFrame.ensure(screen, rc) ? mapFrame.dc : screen;
  double pixels = std::min(rc.right, rc.bottom) / viewSpan;
  auto point = [&](Position p) {
    return POINT{static_cast<LONG>(rc.right / 2 + (p.y - centerY) * pixels),
                 static_cast<LONG>(rc.bottom / 2 - (p.x - centerX) * pixels)};
  };
  // North (world +X) up; west (world +Y) right, matching a top-down Y/X
  // projection.
  const int mapId = mapProfiles[selectedMap].id;
  const bool outdoor = outdoorMapId(mapId);
  const bool drawWowMap = outdoor && worldMaps.loaded &&
                          worldMapMode != WorldMapMode::Off;
  const WorldMapLayer *layer = nullptr;
  if (drawWowMap) {
    layer = findContinentLayer(worldMaps, mapId);
    if (worldMapMode == WorldMapMode::Auto && pixels > 0) {
      const float halfH = float(rc.bottom / (2 * pixels));
      const float halfW = float(rc.right / (2 * pixels));
      float focusX = centerX, focusY = centerY;
      int live = selectedClient();
      if (live >= 0 && live < int(clients.size()) && clients[live]->state.valid) {
        focusX = clients[live]->state.position.x;
        focusY = clients[live]->state.position.y;
      }
      auto zones = zonesForViewport(worldMaps, mapId, centerX - halfH,
                                    centerX + halfH, centerY - halfW,
                                    centerY + halfW, focusX, focusY, viewSpan,
                                    worldMapMode);
      if (!zones.empty()) layer = zones.front();
    }
  }
  const ViewKey view{rc.right,rc.bottom,mapId,centerX,centerY,floorZ,
                     viewSpan,showNavmesh,worldMapMode,layer};
  auto drawBase = [&](HDC dc) {
    FillRect(dc, &rc, panelBrush);
    if (drawWowMap) {
      HDC src = CreateCompatibleDC(dc);
      auto drawLayer = [&](const WorldMapLayer *layer) {
        if (!layer)
          return;
        auto *bmp = worldMapBitmaps.get(worldMaps.directory, layer->image);
        if (!bmp)
          return;
        WorldMapScreenRect dest;
        if (!worldMapToScreenRect(centerX, centerY, viewSpan, *layer, rc.right,
                                  rc.bottom, dest))
          return;
        drawWorldMapLayer(dc, src, bmp->bitmap, bmp->width, bmp->height, dest);
      };
      drawLayer(layer);
      DeleteDC(src);
    }
    HPEN grid = CreatePen(PS_SOLID, 1, drawWowMap ? RGB(70, 78, 72) : RGB(33, 46, 65));
    auto oldPen = SelectObject(dc, grid);
    double step = viewSpan > 700 ? 100 : (viewSpan > 250 ? 50 : 20);
    if (!drawWowMap) {
      for (double x = std::floor((centerX - viewSpan) / step) * step;
           x < centerX + viewSpan; x += step) {
        auto p = point({static_cast<float>(x), centerY, 0});
        MoveToEx(dc, 0, p.y, nullptr);
        LineTo(dc, rc.right, p.y);
      }
      for (double y = std::floor((centerY - viewSpan) / step) * step;
           y < centerY + viewSpan; y += step) {
        auto p = point({centerX, static_cast<float>(y), 0});
        MoveToEx(dc, p.x, 0, nullptr);
        LineTo(dc, p.x, rc.bottom);
      }
    }
    SelectObject(dc, oldPen);
    DeleteObject(grid);
    HPEN polyPen = CreatePen(PS_SOLID, 1, RGB(68, 87, 105));
    HBRUSH polyBrush = CreateSolidBrush(drawWowMap ? RGB(36, 53, 65)
                                                   : RGB(36, 53, 65));
    oldPen = SelectObject(dc, polyPen);
    auto oldBrush = SelectObject(dc, polyBrush);
    if (showNavmesh || !drawWowMap) prepareVisibleMesh();
    if ((showNavmesh || !drawWowMap) && nav.mesh())
      for (int i = 0; i < nav.mesh()->getMaxTiles(); ++i) {
        auto *t = nav.mesh()->getTile(i);
        if (!t || !t->header)
          continue;
        if (pixels <= 0 ||
            t->header->bmax[2] < centerX - rc.bottom / (2 * pixels) - 10 ||
            t->header->bmin[2] > centerX + rc.bottom / (2 * pixels) + 10 ||
            t->header->bmax[0] < centerY - rc.right / (2 * pixels) - 10 ||
            t->header->bmin[0] > centerY + rc.right / (2 * pixels) + 10)
          continue;
        for (int j = 0; j < t->header->polyCount; ++j) {
          const auto &p = t->polys[j];
          if (p.getType() != DT_POLYTYPE_GROUND || p.vertCount < 3)
            continue;
          POINT points[DT_VERTS_PER_POLYGON];
          bool floorMatch = false, visible = false;
          for (int k = 0; k < p.vertCount; ++k) {
            auto world = Navigation::toWorld(&t->verts[p.verts[k] * 3]);
            floorMatch |= std::abs(world.z - floorZ) <= 8;
            points[k] = point(world);
            visible |= points[k].x > -100 && points[k].x < rc.right + 100 &&
                       points[k].y > -100 && points[k].y < rc.bottom + 100;
          }
          if (floorMatch && visible)
            Polygon(dc, points, p.vertCount);
        }
      }
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(polyPen);
    DeleteObject(polyBrush);
  };
  if (mapBase.ensure(screen, rc)) {
    if (cachedView != view) {
      drawBase(mapBase.dc);
      cachedView = view;
    }
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mapBase.dc, 0, 0, SRCCOPY);
  } else {
    cachedView = {};
    drawBase(dc);
  }
  auto strokePath = [&](const std::vector<Position> &pts, COLORREF color,
                        int width, bool close) {
    if (pts.size() < 2)
      return;
    HPEN outline = CreatePen(PS_SOLID, D(width + 2), RGB(12, 16, 22));
    HPEN pen = CreatePen(PS_SOLID, D(width), color);
    auto oldPen = SelectObject(dc, outline);
    auto a = point(pts.front());
    MoveToEx(dc, a.x, a.y, nullptr);
    for (auto p : pts) {
      a = point(p);
      LineTo(dc, a.x, a.y);
    }
    if (close) {
      a = point(pts.front());
      LineTo(dc, a.x, a.y);
    }
    SelectObject(dc, pen);
    a = point(pts.front());
    MoveToEx(dc, a.x, a.y, nullptr);
    for (auto p : pts) {
      a = point(p);
      LineTo(dc, a.x, a.y);
    }
    if (close) {
      a = point(pts.front());
      LineTo(dc, a.x, a.y);
    }
    SelectObject(dc, oldPen);
    DeleteObject(outline);
    DeleteObject(pen);
  };
  strokePath(patrol.points(), RGB(120, 220, 120), 2, patrol.closed());
  if (activeFlightPlan.valid)
    strokePath(activeFlightPlan.points, RGB(255, 196, 72), 3, false);
  if (routedPatrol.complete)
    strokePath(routedPatrol.routed.points(), RGB(80, 200, 255), 2, true);
  for (const auto &leg : routedPatrol.failedLegs) {
    if (leg.size() < 2)
      continue;
    auto pen = CreatePen(PS_DASH, 2, RGB(230, 70, 70));
    auto old = SelectObject(dc, pen);
    auto a = point(leg.front());
    MoveToEx(dc, a.x, a.y, nullptr);
    auto b = point(leg.back());
    LineTo(dc, b.x, b.y);
    SelectObject(dc, old);
    DeleteObject(pen);
  }
  if (route.complete)
    strokePath(route.points, CYAN, 3, false);
  auto dot = [&](Position p, COLORREF color, int size) {
    auto q = point(p);
    auto outlinePen = CreatePen(PS_SOLID, 1, RGB(12, 16, 22));
    auto outlineBr = CreateSolidBrush(RGB(12, 16, 22));
    auto pen = CreatePen(PS_SOLID, 1, color);
    auto br = CreateSolidBrush(color);
    auto op = SelectObject(dc, outlinePen);
    auto ob = SelectObject(dc, outlineBr);
    Ellipse(dc, q.x - D(size) - 1, q.y - D(size) - 1, q.x + D(size) + 1,
            q.y + D(size) + 1);
    SelectObject(dc, pen);
    SelectObject(dc, br);
    Ellipse(dc, q.x - D(size), q.y - D(size), q.x + D(size), q.y + D(size));
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(outlinePen);
    DeleteObject(outlineBr);
    DeleteObject(pen);
    DeleteObject(br);
  };
  if (avoidMobs) {
    HPEN aggro = CreatePen(PS_SOLID, 1, RGB(230, 90, 70));
    HBRUSH hollow = static_cast<HBRUSH>(GetStockObject(HOLLOW_BRUSH));
    auto oldAggroPen = SelectObject(dc, aggro);
    auto oldAggroBrush = SelectObject(dc, hollow);
    for (const auto &mob : mobThreats) {
      auto c = point(mob.position);
      auto edge = point({mob.position.x + mob.radius, mob.position.y,
                         mob.position.z});
      int r = std::max(3, int(std::abs(edge.x - c.x)));
      Ellipse(dc, c.x - r, c.y - r, c.x + r, c.y + r);
    }
    SelectObject(dc, oldAggroPen);
    SelectObject(dc, oldAggroBrush);
    DeleteObject(aggro);
  }
  dot(start, CYAN, 5);
  dot(goal, ORANGE, 6);
  if (recovery.active) dot(corpse, RGB(248,190,98), 9);
  for (auto p : patrol.points())
    dot(p, RGB(120, 220, 120), 4);
  for (const auto &adj : routedPatrol.adjustments)
    dot(adj.to, RGB(255, 210, 80), 6);
  for (auto &c : clients)
    if (c->state.valid && std::abs(c->state.position.z - floorZ) < 8)
      dot(c->state.position, RGB(232, 235, 255), 3);
  int selected = selectedClient();
  const NearbySnapshot *observations = nullptr;
  if (selected >= 0 && selected < static_cast<int>(clients.size()) &&
      clients[selected]->pid == nearbyPid)
    observations =
        nearbyHistory.live(GetTickCount64(), clients[selected]->state);
  size_t flames = 0, visibleFlames = 0, npcs = 0;
  if (observations) {
    auto now = GetTickCount64();
    // Fading, fixed-width history; the stroke is not a hazard radius.
    for (const auto &s : flameTrails.visible(now, trailHistoryMs)) {
      if (std::abs(s.from.z - floorZ) >= 8 || std::abs(s.to.z - floorZ) >= 8)
        continue;
      auto a = point(s.from), b = point(s.to);
      if ((a.x < 0 && b.x < 0) || (a.y < 0 && b.y < 0) ||
          (a.x > rc.right && b.x > rc.right) ||
          (a.y > rc.bottom && b.y > rc.bottom))
        continue;
      double freshness = 1.0 - double(now - s.toMs) / trailHistoryMs;
      COLORREF color = RGB(45 + int(35 * freshness), 80 + int(65 * freshness),
                           100 + int(90 * freshness));
      auto pen = CreatePen(PS_SOLID, D(4), color);
      auto previous = SelectObject(dc, pen);
      if (a.x == b.x && a.y == b.y)
        dot(s.to, color, 2);
      else {
        MoveToEx(dc, a.x, a.y, nullptr);
        LineTo(dc, b.x, b.y);
      }
      SelectObject(dc, previous);
      DeleteObject(pen);
    }
    for (const auto &o : observations->objects) {
      if (!o.positioned)
        continue;
      if (o.coldflame())
        ++flames;
      else if (o.gameObject()) {
        auto info = lookupGatherNode(o.entry);
        if (info.kind != NodeKind::None &&
            std::abs(o.position.z - floorZ) < 8) {
          COLORREF color =
              info.kind == NodeKind::Herb ? RGB(120, 220, 90) : RGB(210, 180, 90);
          auto gp = point(o.position);
          dot(o.position, color, 5);
          textAt(dc, static_cast<int>(gp.x / scale) + 6,
                 static_cast<int>(gp.y / scale) - 6, widen(info.name), color,
                 smallFont);
        }
        continue;
      } else
        ++npcs;
      if (std::abs(o.position.z - floorZ) >= 8)
        continue;
      auto p = point(o.position);
      if (p.x < 0 || p.y < 0 || p.x > rc.right || p.y > rc.bottom)
        continue;
      if (o.coldflame()) {
        ++visibleFlames;
        const COLORREF blue = RGB(90, 184, 255);
        dot(o.position, blue, 6);
        // Facing indicator only. Length is visual, not a predicted flame
        // extent.
        auto tip = point({o.position.x + 4 * std::cos(o.facing),
                          o.position.y + 4 * std::sin(o.facing), o.position.z});
        auto pen = CreatePen(PS_SOLID, D(2), blue);
        auto previous = SelectObject(dc, pen);
        MoveToEx(dc, p.x, p.y, nullptr);
        LineTo(dc, tip.x, tip.y);
        SelectObject(dc, previous);
        DeleteObject(pen);
        textAt(dc, static_cast<int>(p.x / scale) + 8,
               static_cast<int>(p.y / scale) - 8, L"Coldflame", blue,
               smallFont);
      } else if (o.entry == 36612 || showNpcs) {
        COLORREF color = o.entry == 36612 ? RGB(218, 151, 255) : MUTED;
        dot(o.position, color, o.entry == 36612 ? 6 : 3);
        textAt(dc, static_cast<int>(p.x / scale) + 6,
               static_cast<int>(p.y / scale) - 6,
               o.entry == 36612 ? L"Marrowgar" : std::to_wstring(o.entry),
               color, smallFont);
      }
    }
  }
  std::wstring mapTitle = mapProfiles[selectedMap].label;
  if (drawingLoop) mapTitle = L"Click the map to add loop points";
  else if (outdoor && !worldMaps.loaded) mapTitle += L"   /   Grid view";
  auto oldFont=SelectObject(dc,headingFont);
  SIZE size{};
  GetTextExtentPoint32W(dc,mapTitle.c_str(),int(mapTitle.size()),&size);
  SelectObject(dc,oldFont);
  RECT badge{D(16),D(16),std::min(rc.right-D(186),size.cx+D(46)),D(54)};
  box(dc,badge,PANEL,edge,12);
  caption(dc,badge,mapTitle.c_str(),TEXT,headingFont);
  drawZoom(dc,rc);
  if (dc != screen)
    BitBlt(screen, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
  EndPaint(h, &ps);
  return 0;
}
void layout() {
  RECT r;
  GetClientRect(mainWindow, &r);
  int w = static_cast<int>(r.right / scale),
      h = static_cast<int>(r.bottom / scale);
  auto previous=std::move(currentLayout);
  currentLayout=ui::computeLayout(std::max(w,1),std::max(h,1),selectedTab);
  for (const auto &item : previous.items)
    if (item.sidebar && !ui::findItem(currentLayout,item.id))
      ShowWindow(GetDlgItem(mainWindow,item.id),SW_HIDE);
  for (const auto &item : currentLayout.items) {
    HWND control = item.id == 203 ? canvas : GetDlgItem(mainWindow, item.id);
    if (!control)
      continue;
    if (item.visible) {
      auto r=item.rect;
      if (item.dropH)
        SendMessageW(control,CB_SETITEMHEIGHT,-1,D(r.h)-6);
      if (item.id==INTERACT_KEY || item.id==MOUNT_KEY) {
        r.x+=5; r.y+=7; r.w-=10; r.h-=14;
      }
      MoveWindow(control,D(r.x),D(r.y),D(r.w),D(r.h+item.dropH),TRUE);
      if (item.id==ui::ACTIVITY) {
        RECT inner{D(10),D(6),D(r.w-10),D(r.h-6)};
        SendMessageW(control,EM_SETRECT,0,(LPARAM)&inner);
        SendMessageW(control,EM_SCROLLCARET,0,0);
      }
      ShowWindow(control, SW_SHOW);
    } else {
      ShowWindow(control, SW_HIDE);
    }
  }
  RedrawWindow(mainWindow, nullptr, nullptr,
               RDW_INVALIDATE | RDW_ALLCHILDREN);
}
LRESULT CALLBACK windowProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE: {
    mainWindow = h;
    mapCombo = child(L"COMBOBOX", L"", MAP_SELECT,
                     CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP);
    for (const auto &profile : mapProfiles)
      SendMessageW(mapCombo, CB_ADDSTRING, 0,
                   reinterpret_cast<LPARAM>(profile.label));
    SendMessageW(mapCombo, CB_SETCURSEL, selectedMap, 0);
    processCombo = child(L"COMBOBOX", L"", PROCESSES,
                         CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP);
    child(L"STATIC", L"Process Attachment", SEC_CLIENT);
    child(L"STATIC", L"Route Settings", SEC_ROUTE);
    child(L"STATIC", L"Gathering Settings", SEC_GATHER);
    child(L"STATIC", L"Map Settings", SEC_OVERLAY);
    child(L"STATIC", L"Clients and Activity", SEC_DIAG);
    child(L"STATIC", L"Controls", SEC_CONTROLS);
    child(L"STATIC", L"Interact", LABEL_INTERACT);
    child(L"STATIC", L"Mount", LABEL_MOUNT);
    child(L"BUTTON", L"Refresh", REFRESH, WS_TABSTOP);
    child(L"BUTTON", L"Attach", ATTACH, WS_TABSTOP);
    child(L"BUTTON", L"Detach selected", DETACH, WS_TABSTOP);
    child(L"BUTTON", L"Export diagnostics", EXPORT, WS_TABSTOP);
    child(L"EDIT", L"", ui::ACTIVITY, ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_TABSTOP);
    child(L"BUTTON", L"Gather", TAB_GATHER, WS_TABSTOP);
    child(L"BUTTON", L"Route", TAB_ROUTE, WS_TABSTOP);
    child(L"BUTTON", L"Map", TAB_MAP, WS_TABSTOP);
    child(L"BUTTON", L"Log", TAB_DIAG, WS_TABSTOP);
    statusLabel = child(L"STATIC", attachStatus.c_str(), 200);
    roster =
        child(L"LISTBOX", L"", ROSTER,
              LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP);
    SendMessageW(roster, LB_SETHORIZONTALEXTENT, D(1000), 0);
    for (int i = 0; i < 6; ++i)
      edits[i] = child(L"EDIT", L"", 300 + i, ES_AUTOHSCROLL | WS_TABSTOP);
    child(L"BUTTON", L"Stop   F8", STOP, WS_TABSTOP);
    child(L"BUTTON", L"Herbs", TOGGLE_HERBS, BS_AUTOCHECKBOX | WS_TABSTOP);
    child(L"BUTTON", L"Mining", TOGGLE_MINING, BS_AUTOCHECKBOX | WS_TABSTOP);
    child(L"BUTTON", L"Chests", TOGGLE_CHESTS, BS_AUTOCHECKBOX | WS_TABSTOP);
    child(L"BUTTON", L"Skinning", TOGGLE_SKIN, BS_AUTOCHECKBOX | WS_TABSTOP);
    SendMessageW(GetDlgItem(h, TOGGLE_HERBS), BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(GetDlgItem(h, TOGGLE_MINING), BM_SETCHECK, BST_CHECKED, 0);
    child(L"BUTTON", L"Corpse run", REVIVE, BS_AUTOCHECKBOX | WS_TABSTOP);
    SendMessageW(GetDlgItem(h, REVIVE), BM_SETCHECK, BST_CHECKED, 0);
    child(L"EDIT", L"G", INTERACT_KEY, ES_AUTOHSCROLL | WS_TABSTOP);
    child(L"EDIT", L"", MOUNT_KEY, ES_AUTOHSCROLL | WS_TABSTOP);
    child(L"BUTTON", L"Draw loop", LOOP_DRAW, WS_TABSTOP);
    child(L"BUTTON", L"Clear loop", LOOP_CLEAR, WS_TABSTOP);
    child(L"BUTTON", L"Save loop", LOOP_SAVE, WS_TABSTOP);
    child(L"BUTTON", L"Load loop", LOOP_LOAD, WS_TABSTOP);
    child(L"BUTTON", L"Level flight Z", LEVEL_FLIGHT_Z,
          BS_AUTOCHECKBOX | WS_TABSTOP);
    SendMessageW(GetDlgItem(h, LEVEL_FLIGHT_Z), BM_SETCHECK, BST_CHECKED, 0);
    child(L"BUTTON", L"Save leveled XML", SAVE_LEVELED, WS_TABSTOP);
    child(L"BUTTON", L"Start gathering", GATHER, WS_TABSTOP);
    child(L"BUTTON", L"Smooth flight", SMOOTH_FLIGHT,
          BS_AUTOCHECKBOX | WS_TABSTOP);
    SendMessageW(GetDlgItem(h, SMOOTH_FLIGHT), BM_SETCHECK, BST_CHECKED, 0);
    child(L"BUTTON", L"DLL harvesting", DLL_HARVEST,
          BS_AUTOCHECKBOX | WS_TABSTOP);
    SendMessageW(GetDlgItem(h, DLL_HARVEST), BM_SETCHECK, BST_CHECKED, 0);
    harvestViaDll = true;
    routeLabel = child(L"STATIC", routeStatus.c_str(), 201);
    movementLabel = child(L"STATIC", movementStatus.c_str(), 204);
    meshLabel = child(L"STATIC", L"Loading navigation data...", 202);
    canvas = child(L"ICCMapCanvas", L"", 203);
    child(L"BUTTON", L"Center on player", CENTER_LIVE, WS_TABSTOP);
    child(L"BUTTON", L"Nearby NPC IDs", SHOW_NPCS,
          BS_AUTOCHECKBOX | WS_TABSTOP);
    HWND trailCombo = child(L"COMBOBOX", L"", TRAIL_HISTORY,
                            CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP);
    for (const auto duration : trailDurations) {
      std::wstring label = duration ? L"Trail history: " +
                                          std::to_wstring(duration / 1000) +
                                          L" seconds"
                                    : L"Trail history: off";
      SendMessageW(trailCombo, CB_ADDSTRING, 0,
                   reinterpret_cast<LPARAM>(label.c_str()));
    }
    SendMessageW(trailCombo, CB_SETCURSEL, 2, 0);
    child(L"BUTTON", L"In-game overlay", OVERLAY,
          BS_AUTOCHECKBOX | WS_TABSTOP);
    child(L"BUTTON", L"In-game path", INGAME_PATH,
          BS_AUTOCHECKBOX | WS_TABSTOP);
    SendMessageW(GetDlgItem(mainWindow, INGAME_PATH), BM_SETCHECK, BST_CHECKED,
                 0);
    child(L"STATIC", L"Overlay off.", 205);
    HWND rangeCombo =
        child(L"COMBOBOX", L"", OVERLAY_RANGE, CBS_DROPDOWNLIST | WS_TABSTOP);
    for (float range : overlayRanges) {
      std::wstring label =
          std::to_wstring(int(range)) + L" yd player range guide";
      SendMessageW(rangeCombo, CB_ADDSTRING, 0,
                   reinterpret_cast<LPARAM>(label.c_str()));
    }
    SendMessageW(rangeCombo, CB_SETCURSEL, 0, 0);
    worldMapCombo = child(L"COMBOBOX", L"", WORLDMAP_MODE,
                          CBS_DROPDOWNLIST | WS_TABSTOP);
    SendMessageW(worldMapCombo, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"WoW map: Auto (Continent + Zone)"));
    SendMessageW(worldMapCombo, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"WoW map: Continent Only"));
    SendMessageW(worldMapCombo, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"WoW map: Off"));
    SendMessageW(worldMapCombo, CB_SETCURSEL, 0, 0);
    child(L"BUTTON", L"Navmesh", SHOW_NAVMESH,
          BS_AUTOCHECKBOX | WS_TABSTOP);
    fillCoordinates();
    refresh();
    hotkeyRegistered = RegisterHotKey(h, STOP_HOTKEY, MOD_NOREPEAT, VK_F8);
    hotkeyReady = movementStopHotkeyReady(hotkeyRegistered);
    inputReady = keyboard.initialize();
    backgroundInputReady = backgroundInput.initialize();
    wasdInputReady = wasdInput.initialize();
    if (!movementWorkerReady()) {
      movementStatus =
          L"Movement disabled: input worker unavailable. Restart Navigator.";
      SetWindowTextW(movementLabel, movementStatus.c_str());
    } else if (!hotkeyRegistered) {
      log(L"F8 RegisterHotKey is already held by another process. This "
          L"Navigator instance will poll F8 on the movement timer instead.");
    }
    updateRoster();
    startKeepalive();
    SetTimer(h, 1, 500, nullptr);
    SetTimer(h, 2, 50, nullptr);
    SetTimer(h, 3, 50, nullptr);
    SetTimer(h, 4, 33, nullptr);
    PostMessageW(h, WM_APP, 0, 0);
    return 0;
  }
  case WM_APP: {
    loadMap();
    return 0;
  }
  case WM_DISPLAYCHANGE:
    cachedView = {};
    mapBase.clear();
    mapFrame.clear();
    InvalidateRect(canvas, nullptr, FALSE);
    return 0;
  case WM_SIZE:
    if (wp == SIZE_MINIMIZED) return 0;
    if (currentLayout.windowW != int(LOWORD(lp) / scale) ||
        currentLayout.windowH != int(HIWORD(lp) / scale))
      layout();
    else
      RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    return 0;
  case WM_GETMINMAXINFO: {
    auto *m = reinterpret_cast<MINMAXINFO *>(lp);
    RECT minimum{0,0,D(ui::kMinW)+1,D(ui::kMinH)+1};
    AdjustWindowRect(&minimum,WS_OVERLAPPEDWINDOW,FALSE);
    m->ptMinTrackSize = {minimum.right-minimum.left, minimum.bottom-minimum.top};
    return 0;
  }
  case WM_TIMER:
    noteUiProgress();
    if (wp == 4) {
      overlayTick();
      std::wstring status = widen(gameOverlay.status);
      wchar_t previous[256]{};
      GetWindowTextW(GetDlgItem(h, 205), previous, 256);
      if (status != previous)
        SetWindowTextW(GetDlgItem(h, 205), status.c_str());
      return 0;
    }
    if (wp == 3) {
      nearbyTick();
      return 0;
    }
    if (wp == 2) {
      movementTick();
      return 0;
    }
    for (auto &c : clients)
      c->poll();
    updateRoster();
    if (!IsIconic(h) && !clients.empty()) InvalidateRect(canvas, nullptr, FALSE);
    return 0;
  case WM_HOTKEY:
    if (wp == STOP_HOTKEY && (armed || moving))
      stopMovement(L"Stopped with F8.");
    return 0;
  case WM_ENTERSIZEMOVE:
  case WM_ENTERMENULOOP:
    uiModal = true;
    noteUiProgress();
    if ((armed || moving) && !unfocusedMovement() && !gatherMode)
      stopMovement(L"Stopped while interacting with the Navigator window.");
    break;
  case WM_EXITSIZEMOVE:
  case WM_EXITMENULOOP:
    uiModal = false;
    noteUiProgress();
    break;
  case WM_MOUSEWHEEL: {
    POINT screenPt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    POINT pt = screenPt;
    ScreenToClient(canvas, &pt);
    RECT rc;
    GetClientRect(canvas, &rc);
    if (pt.x >= 0 && pt.y >= 0 && pt.x < rc.right && pt.y < rc.bottom) {
      int delta = GET_WHEEL_DELTA_WPARAM(wp);
      viewSpan =
          std::clamp(viewSpan * (delta > 0 ? 1 / 1.2 : 1.2), 30.0, 10000.0);
      InvalidateRect(canvas, nullptr, FALSE);
    }
    return 0;
  }
  case WM_COMMAND:
    if (lp && (HIWORD(wp)==CBN_SELCHANGE || HIWORD(wp)==CBN_CLOSEUP))
      InvalidateRect(reinterpret_cast<HWND>(lp),nullptr,FALSE);
    if ((LOWORD(wp)==INTERACT_KEY || LOWORD(wp)==MOUNT_KEY) &&
        (HIWORD(wp)==EN_SETFOCUS || HIWORD(wp)==EN_KILLFOCUS))
      InvalidateRect(h,nullptr,FALSE);
    switch (LOWORD(wp)) {
    case WORLDMAP_MODE:
      if (HIWORD(wp) == CBN_SELCHANGE) {
        int i = int(SendMessageW(worldMapCombo, CB_GETCURSEL, 0, 0));
        if (i >= 0 && i <= 2)
          worldMapMode = static_cast<WorldMapMode>(i);
        InvalidateRect(canvas, nullptr, FALSE);
      }
      break;
    case SHOW_NAVMESH:
      showNavmesh = SendMessageW(GetDlgItem(h, SHOW_NAVMESH), BM_GETCHECK, 0,
                                 0) == BST_CHECKED;
      InvalidateRect(canvas, nullptr, FALSE);
      break;
    case INGAME_PATH:
      ingamePathEnabled = SendMessageW(GetDlgItem(h, INGAME_PATH), BM_GETCHECK, 0,
                                       0) == BST_CHECKED;
      publishIngamePath();
      overlayTick();
      break;
    case OVERLAY:
      overlayEnabled = SendMessageW(GetDlgItem(h, OVERLAY), BM_GETCHECK, 0,
                                    0) == BST_CHECKED;
      overlayPollAt = 0;
      overlayTick();
      break;
    case OVERLAY_RANGE:
      if (HIWORD(wp) == CBN_SELCHANGE) {
        int i =
            int(SendMessageW(GetDlgItem(h, OVERLAY_RANGE), CB_GETCURSEL, 0, 0));
        if (i >= 0 && i < int(std::size(overlayRanges)))
          overlayRange = overlayRanges[i];
      }
      break;
    case TRAIL_HISTORY:
      if (HIWORD(wp) == CBN_SELCHANGE) {
        int index = static_cast<int>(
            SendMessageW(GetDlgItem(h, TRAIL_HISTORY), CB_GETCURSEL, 0, 0));
        if (index >= 0 && index < static_cast<int>(std::size(trailDurations)))
          trailHistoryMs = trailDurations[index];
        InvalidateRect(canvas, nullptr, FALSE);
      }
      break;
    case CENTER_LIVE: {
      int i = selectedClient();
      if (i >= 0 && i < static_cast<int>(clients.size()) &&
          clients[i]->state.valid) {
        const auto p = clients[i]->state.position;
        centerX = p.x;
        centerY = p.y;
        floorZ = p.z;
        viewSpan = 100;
        nav.prepare(p, 900.f);
        InvalidateRect(canvas, nullptr, FALSE);
      }
      break;
    }
    case SHOW_NPCS:
      showNpcs = SendMessageW(GetDlgItem(h, SHOW_NPCS), BM_GETCHECK, 0, 0) ==
                 BST_CHECKED;
      InvalidateRect(canvas, nullptr, FALSE);
      break;
    case TAB_GATHER:
    case TAB_ROUTE:
    case TAB_MAP:
    case TAB_DIAG:
      selectedTab = LOWORD(wp) == TAB_ROUTE   ? ui::TabRoute
                    : LOWORD(wp) == TAB_MAP   ? ui::TabMap
                    : LOWORD(wp) == TAB_DIAG  ? ui::TabDiag
                                              : ui::TabGather;
      layout();
      break;
    case DLL_HARVEST:
      harvestViaDll = dllHarvestChecked();
      if (!harvestViaDll)
        harvestAttachDiag = L"dll harvest off";
      break;
    case GATHER:
      startGather();
      break;
    case GATHER_STOP:
    case STOP:
      stopMovement(L"Stopped by user.");
      break;
    case LOOP_DRAW:
      flyingRoute = false;
      gather.setFlyingRoute(false);
      drawingLoop = !drawingLoop;
      SetWindowTextW(GetDlgItem(h, LOOP_DRAW),
                     drawingLoop ? L"Drawing loop" : L"Draw loop");
      routeStatus = drawingLoop
                        ? L"Click the map to add closed-loop waypoints."
                        : L"Loop drawing off. Click the map to place a destination.";
      showRouteStatus();
      break;
    case LOOP_CLEAR:
      patrol.clear();
      flyingRoute = false;
      gather.setFlyingRoute(false);
      gather.setLoop(patrol);
      drawingLoop = false;
      SetWindowTextW(GetDlgItem(h, LOOP_DRAW), L"Draw loop");
      routeStatus = L"Patrol loop cleared.";
      showRouteStatus();
      movementControls();
      break;
    case LOOP_SAVE: {
      wchar_t file[MAX_PATH] = L"gather-loop.txt";
      OPENFILENAMEW of{};
      of.lStructSize = sizeof(of);
      of.hwndOwner = mainWindow;
      of.lpstrFilter = L"Patrol loop\0*.txt\0\0";
      of.lpstrFile = file;
      of.nMaxFile = MAX_PATH;
      of.lpstrDefExt = L"txt";
      of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
      if (GetSaveFileNameW(&of) &&
          savePatrolLoop(narrow(file), mapProfiles[selectedMap].id, patrol))
        routeStatus = L"Patrol loop saved.";
      else
        routeStatus = L"Could not save the patrol loop.";
      showRouteStatus();
      break;
    }
    case LOOP_LOAD: {
      wchar_t file[MAX_PATH] = L"gather-loop.txt";
      OPENFILENAMEW of{};
      of.lStructSize = sizeof(of);
      of.hwndOwner = mainWindow;
      of.lpstrFilter =
          L"Gather routes\0*.txt;*.xml\0GathererProfile XML\0*.xml\0Patrol loop\0*.txt\0\0";
      of.lpstrFile = file;
      of.nMaxFile = MAX_PATH;
      of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
      int mapId = mapProfiles[selectedMap].id;
      bool loadedFlying = false;
      if (GetOpenFileNameW(&of)) {
        const std::string path = narrow(file);
        std::ifstream preview(path);
        std::ostringstream previewText;
        previewText << preview.rdbuf();
        if (looksLikeGathererProfile(previewText.str())) {
          auto profile = parseGathererProfileXml(previewText.str());
          const bool forgeHeights=profile.valid && profile.flying &&
              previewText.str().find("<!-- RouteForge 2: checked flight heights -->")!=std::string::npos;
          if(restoreLevelAfterForge) levelFlightZ=true;
          restoreLevelAfterForge=forgeHeights && levelFlightZ;
          if(forgeHeights) levelFlightZ=false;
          SendMessageW(GetDlgItem(h,LEVEL_FLIGHT_Z),BM_SETCHECK,
                       levelFlightZ?BST_CHECKED:BST_UNCHECKED,0);
          if (profile.flying)
            mapId = 571;
          int idx = mapProfileIndex(mapId);
          if (idx >= 0 && idx != selectedMap) {
            selectedMap = idx;
            SendMessageW(mapCombo, CB_SETCURSEL, selectedMap, 0);
            loadMap();
          }
          if (applyFlyingProfile(profile, routeStatus)) {
            checkedForgeRoute = forgeHeights;
            if(forgeHeights) routeStatus=L"RouteForge loop loaded with its checked flight heights.";
            loadedFlying = profile.flying;
            framePatrol();
          }
          else
            routeStatus = L"Could not load a closed patrol loop or flying XML.";
        } else if (loadPatrolOrGathererProfile(path, mapId, patrol,
                                               loadedFlying)) {
          checkedForgeRoute = false;
          flyingRoute = loadedFlying;
          gather.setFlyingRoute(flyingRoute);
          snapPatrolToMesh();
          gather.setLoop(patrol);
          framePatrol();
          routeStatus = L"Patrol loop loaded.";
        } else
          routeStatus = L"Could not load a closed patrol loop or flying XML.";
      } else
        routeStatus = L"Could not load a closed patrol loop or flying XML.";
      showRouteStatus();
      movementControls();
      break;
    }
    case LEVEL_FLIGHT_Z:
      restoreLevelAfterForge=false;
      levelFlightZ = SendMessageW(GetDlgItem(h, LEVEL_FLIGHT_Z), BM_GETCHECK, 0,
                                  0) == BST_CHECKED;
      if (rawFlyingProfile.valid && rawFlyingProfile.flying) {
        applyFlyingProfile(rawFlyingProfile, routeStatus);
        framePatrol();
      }
      else
        routeStatus = levelFlightZ ? L"Level flight Z is on."
                                   : L"Level flight Z is off; raw XML Z is kept.";
      showRouteStatus();
      break;
    case SAVE_LEVELED: {
      if (!rawFlyingProfile.valid || !rawFlyingProfile.flying) {
        routeStatus = L"Load a flying GathererProfile before saving leveled XML.";
        showRouteStatus();
        break;
      }
      FlightFloorFn floor;
      if (nav.mesh() || vmaps.loaded() || terrain.enabled())
        floor = flyingObstacleFloor;
      auto leveled = levelFlyingRoute(rawFlyingProfile, floor);
      if (floor && (terrain.enabled() || vmaps.loaded())) {
        leveled.profile = reshapeFlyingRoute(leveled.profile, flyingSegmentBlocked);
        leveled.profile = spatial::reshapeFlyingRoutePlanner(
            leveled.profile, flightPlanner.planner(), flightPlanner.grid());
        leveled = levelFlyingRoute(leveled.profile, floor);
      }
      wchar_t file[MAX_PATH] = L"leveled-flying.xml";
      OPENFILENAMEW of{};
      of.lStructSize = sizeof(of);
      of.hwndOwner = mainWindow;
      of.lpstrFilter = L"GathererProfile XML\0*.xml\0\0";
      of.lpstrFile = file;
      of.nMaxFile = MAX_PATH;
      of.lpstrDefExt = L"xml";
      of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
      if (GetSaveFileNameW(&of) &&
          saveGathererProfileFile(narrow(file), leveled.profile))
        routeStatus = L"Leveled GathererProfile saved. " + widen(leveled.summary);
      else
        routeStatus = L"Could not save the leveled GathererProfile.";
      showRouteStatus();
      break;
    }
    case TOGGLE_HERBS:
    case TOGGLE_MINING:
    case TOGGLE_CHESTS:
    case TOGGLE_SKIN:
      applyGatherToggles();
      break;
    case MAP_SELECT:
      if (HIWORD(wp) == CBN_SELCHANGE) {
        int chosen =
            static_cast<int>(SendMessageW(mapCombo, CB_GETCURSEL, 0, 0));
        if (chosen >= 0 && chosen < mapProfileCount && chosen != selectedMap) {
          selectedMap = chosen;
          flameTrails.clear();
          nearbyHistory.clear();
          loadMap();
        }
      }
      break;
    case REFRESH:
      refresh();
      break;
    case ATTACH:
      attach();
      break;
    case DETACH:
      detach();
      break;
    case EXPORT:
      exportReport();
      break;
    case ZOOM_IN:
      viewSpan = std::max(30.0, viewSpan / 1.5);
      InvalidateRect(canvas, nullptr, FALSE);
      break;
    case ZOOM_OUT:
      viewSpan = std::min(10000.0, viewSpan * 1.5);
      InvalidateRect(canvas, nullptr, FALSE);
      break;
    case ROSTER:
      if (HIWORD(wp) == LBN_SELCHANGE)
        updateRoster();
      break;
    default:
      if (LOWORD(wp) >= 300 && LOWORD(wp) < 306 && HIWORD(wp) == EN_CHANGE &&
          routeLabel) {
        if (!fillingCoordinates) {
          if ((armed || moving) && !gatherMode)
            stopMovement(L"Stopped because coordinates changed.");
          if (LOWORD(wp) >= 303)
            capturedEnd = true;
          else
            capturedStart = true;
          movementControls();
        }
        route = {};
        routeStatus = L"Coordinates changed. Click Calculate route to update "
                      L"the preview.";
        showRouteStatus();
      }
      break;
    }
    return 0;
  case WM_MEASUREITEM: {
    auto item=reinterpret_cast<MEASUREITEMSTRUCT *>(lp);
    item->itemHeight=D(30);
    return TRUE;
  }
  case WM_DRAWITEM: {
    auto item=reinterpret_cast<DRAWITEMSTRUCT *>(lp);
    if (item->CtlType!=ODT_COMBOBOX) break;
    if (item->itemState & ODS_COMBOBOXEDIT) {
      InvalidateRect(item->hwndItem,nullptr,FALSE);
      return TRUE;
    }
    RECT r=item->rcItem;
    SetDCBrushColor(item->hDC,item->itemState & ODS_SELECTED ? RGB(33,58,97) : surface);
    FillRect(item->hDC,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    if (item->itemID!=UINT(-1)) {
      auto n=SendMessageW(item->hwndItem,CB_GETLBTEXTLEN,item->itemID,0);
      if (n>=0) {
        std::wstring name(n+1,0);
        SendMessageW(item->hwndItem,CB_GETLBTEXT,item->itemID,(LPARAM)name.data());
        r.left+=D(10);
        caption(item->hDC,r,name.c_str(),TEXT,font,DT_SINGLELINE|DT_VCENTER);
      }
    }
    return TRUE;
  }
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HDC dc=reinterpret_cast<HDC>(wp);
    SetTextColor(dc,TEXT);
    SetBkColor(dc,surface);
    return reinterpret_cast<LRESULT>(surfaceBrush);
  }
  case WM_ERASEBKGND: return 1;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc=BeginPaint(h,&ps);
    RECT r;
    GetClientRect(h,&r);
    FillRect(dc,&r,bgBrush);
    RECT bar{0,r.bottom-D(ui::kStatusBarH),r.right,r.bottom};
    FillRect(dc,&bar,panelBrush);
    for (auto &c:currentLayout.cards)
      box(dc,{D(c.x),D(c.y),D(c.right()),D(c.bottom())},PANEL,edge,11);
    int y=D(currentLayout.windowH<845 ? 22 : 28);
    box(dc,{D(16),y-D(14),D(44),y+D(14)},accent,accent);
    POINT arrow[]={{D(37),y-D(8)},{D(32),y+D(8)},{D(29),y+D(2)},{D(22),y-D(1)}};
    auto old=SelectObject(dc,GetStockObject(WHITE_BRUSH));
    auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
    Polygon(dc,arrow,4);
    SelectObject(dc,old);
    SelectObject(dc,pen);
    caption(dc,{D(54),0,D(380),2*y},L"ICC Navigator",TEXT,titleFont,DT_SINGLELINE|DT_VCENTER);
    if (auto key=ui::findItem(currentLayout,INTERACT_KEY)) {
      int top=D(key->rect.y-8);
      line(dc,D(32),top,D(368),top,edge,1);
      for (int id:{INTERACT_KEY,MOUNT_KEY}) {
        auto k=ui::findItem(currentLayout,id)->rect;
        RECT cap{D(k.x),D(k.y),D(k.right()),D(k.bottom())};
        box(dc,cap,edge,edge);
        cap.bottom-=D(2);
        box(dc,cap,surface,GetFocus()==GetDlgItem(h,id) ? accent : RGB(67,76,92));
      }
    }
    EndPaint(h,&ps);
    return 0;
  }
  case WM_DESTROY:
    mapBase.clear();
    mapFrame.clear();
    worldMapBitmaps.clear();
    gameOverlay.shutdown();
    flightPlanner.stop();
    KillTimer(h, 3);
    KillTimer(h, 4);
    stopKeepalive();
    keyboard.shutdown();
    backgroundInput.shutdown();
    wasdInput.shutdown();
    if (hotkeyRegistered)
      UnregisterHotKey(h, STOP_HOTKEY);
    KillTimer(h, 1);
    KillTimer(h, 2);
    clients.clear();
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
  SetProcessDPIAware();
  HDC screen = GetDC(nullptr);
  scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.0;
  ReleaseDC(nullptr, screen);
  RECT workArea{};
  if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0)) {
    scale = std::max(
        0.65, std::min({scale, (workArea.right - workArea.left - 24) / 1360.0,
                        (workArea.bottom - workArea.top - 24) / 900.0}));
  }
  wchar_t path[32768];
  DWORD count = GetModuleFileNameW(nullptr, path, 32768);
  if (!count || count >= 32768)
    return 1;
  appDir = fs::path(path).parent_path();
  // Start on the first available map, including Northrend-only installations.
  bool installed = false;
  for (int i = 0; i < mapProfileCount; ++i) {
    if (!resolveMapDirectory(appDir, mapProfiles[i].id).empty()) {
      installed = true;
      selectedMap = i;
      start = mapProfiles[i].sampleStart;
      goal = mapProfiles[i].sampleEnd;
      break;
    }
  }
  const auto setup = appDir / L"NavigatorSetup.exe";
  std::error_code setupError;
  const bool incomplete = fs::is_regular_file(appDir / L".setup" / L"installing", setupError);
  if ((!installed || incomplete) && fs::is_regular_file(setup, setupError)) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(setup.c_str(), nullptr, nullptr, nullptr, FALSE, 0,
                       nullptr, appDir.c_str(), &si, &pi)) {
      CloseHandle(pi.hProcess);
      CloseHandle(pi.hThread);
      return 0;
    }
    MessageBoxW(nullptr, L"Open NavigatorSetup.exe to prepare the maps.",
                L"Navigator setup", MB_ICONWARNING);
  }
  navigatorLog().setDirectory(appDir / L"logs");
  navigatorLog().write("combat","Gather keys 2 and 3. SpellHost disabled.");
  navigatorLog().write("start", std::string("ICC Navigator ") + kNavigatorVersion +
                                    " " + ICC_NAVIGATOR_GIT_SHA);
  font = CreateFontW(-D(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                     CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
  titleFont =
      CreateFontW(-D(20), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                  CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
  smallFont =
      CreateFontW(-D(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                  CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
  LOGFONTW lf{};
  GetObjectW(font,sizeof(lf),&lf);
  lf.lfWeight=FW_BOLD;
  headingFont=CreateFontIndirectW(&lf);
  surfaceBrush=CreateSolidBrush(surface);
  bgBrush = CreateSolidBrush(BG);
  panelBrush = CreateSolidBrush(PANEL);
  WNDCLASSW c{};
  c.hInstance = instance;
  c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  c.lpfnWndProc = canvasProc;
  c.lpszClassName = L"ICCMapCanvas";
  RegisterClassW(&c);
  c.lpfnWndProc = windowProc;
  c.lpszClassName = L"ICCNavigator";
  c.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  RegisterClassW(&c);
  HWND window = CreateWindowExW(
      0, L"ICCNavigator", L"ICC Navigator and RouteForge created by HighCard9  |  Copyright (c) 2026 HighCard9  |  https://github.com/HighCard9/icc-navigator",
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CW_USEDEFAULT,
      CW_USEDEFAULT,
      D(ui::kDefaultW), D(ui::kDefaultH), nullptr, nullptr, instance, nullptr);
  if (!window)
    return 2;
  if (HMODULE dwm=LoadLibraryW(L"dwmapi.dll")) {
    using SetAttr=HRESULT(WINAPI *)(HWND,DWORD,LPCVOID,DWORD);
    if (auto set=reinterpret_cast<SetAttr>(GetProcAddress(dwm,"DwmSetWindowAttribute"))) {
      BOOL dark=TRUE;
      if (FAILED(set(window,20,&dark,sizeof(dark)))) set(window,19,&dark,sizeof(dark));
    }
    FreeLibrary(dwm);
  }
  ShowWindow(window, show);
  UpdateWindow(window);
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (!IsDialogMessageW(window, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  DeleteObject(font);
  DeleteObject(titleFont);
  DeleteObject(headingFont);
  DeleteObject(surfaceBrush);
  DeleteObject(smallFont);
  DeleteObject(bgBrush);
  DeleteObject(panelBrush);
  return 0;
}
