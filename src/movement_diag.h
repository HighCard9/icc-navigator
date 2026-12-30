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
#include "defense_trace.h"
#include "navigation.h"
#include "routed_patrol.h"
#include <cmath>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

struct MovementTickSample {
  uint64_t t = 0;
  uint64_t dt = 0;
  std::string state;
  Position pos{};
  float facing = 0;
  float speed = 0;
  size_t waypoint = 0;
  Position aim{};
  float headingError = 0;
  bool w = false, a = false, d = false, jump = false, rightClick = false;
  uint64_t wHeldMs = 0;
  std::string forwardGate;
  int unstickAttempts = 0;
  float stallMs = 0;
  float stallDisp = 0;
  int replanCount = 0;
  std::string replanReason;
  std::string vmapHit;
  std::string turnMethod = "mouse";
  float facingDelta = 0;
  bool vmapJumpable = false;
  float vmapDistance = 0;
  Position vmapPoint{};
  bool swimming = false;
  float loopS = 0;
  float snapDist = 0;
  float lateralOffset = 0;
  bool mounted = false, casting = false, channeling = false, lootOpen = false;
  bool targetPresent = false, sawCast = false;
  bool flying = false, canFly = false, falling = false, ascend = false,
       descend = false;
  float pitch = 0;
  float dist3d = 0;
  std::string flightState;
  std::string spatialProbe;
  std::string spatialSource;
  std::string terrainStatus;
  float terrainZ = 0;
  bool corridorCached = false;
  int planMs = 0, planExpanded = 0;
  bool planDirect = false;
};

struct MovementEvent {
  uint64_t t = 0;
  std::string kind;
  std::string reason;
};

struct RouteDiagSample {
  uint64_t t = 0;
  std::string kind;
  RouteResult route;
};

struct HarvestTickWindow {
  uint64_t callAt = 0;
  uint64_t closeAt = 0;
  std::vector<MovementTickSample> ticks;
};

class MovementDiag {
  std::deque<MovementTickSample> ticks_;
  std::vector<HarvestTickWindow> harvestWindows_;
  std::deque<MovementEvent> events_;
  std::deque<RouteDiagSample> routes_;
  uint64_t lastTickAt_ = 0;
  uint64_t startedAt_ = 0, stoppedAt_ = 0, dropped_ = 0;
  uint64_t lastHeartbeatAt_ = 0;
  uint64_t maxTickGapMs_ = 0;
  int tickGaps_ = 0;
  uint64_t wHeldSince_ = 0;
  uint64_t wHeldTotalMs_ = 0;
  float distanceMoved_ = 0;
  Position lastPos_{};
  bool havePos_ = false;
  int replans_ = 0, unsticks_ = 0, harvests_ = 0, harvestAttempts_ = 0, jumps_ = 0;
  std::string lastStop_;
  std::string mode_;
  RoutedPatrolLoop loopPlan_{};

  static std::string esc(const std::string &s) {
    std::string r;
    for (unsigned char c : s) {
      if (c == '"' || c == '\\')
        r += '\\';
      if (c >= 32)
        r += char(c);
    }
    return r;
  }

public:
  static constexpr uint64_t kWindowMs = 300000;
  bool hasMovement() const { return !ticks_.empty(); }
  void resetPositionSample() { havePos_=false; }
  void writeRun(std::ostream& out,const char* version,const char* sha) const {
    out<<"{\n";
    writeSummary(out,version,sha,"","");
    out<<",\n";writeTicks(out);
    out<<",\n";writeEvents(out);
    out<<",\n";writeRoutes(out);
    out<<",\n";writeHarvestWindows(out);
    out<<"\n}";
  }

  void reset(const std::string &mode, uint64_t now = 0) {
    startedAt_ = now; stoppedAt_ = dropped_ = 0;
    ticks_.clear();
    events_.clear();
    routes_.clear();
    harvestWindows_.clear();
    lastTickAt_ = lastHeartbeatAt_ = maxTickGapMs_ = wHeldSince_ =
        wHeldTotalMs_ = 0;
    tickGaps_ = 0;
    distanceMoved_ = 0;
    havePos_ = false;
    replans_ = unsticks_ = harvests_ = harvestAttempts_ = jumps_ = 0;
    lastStop_.clear();
    mode_ = mode;
  }
  void setLoopPlan(const RoutedPatrolLoop &plan) { loopPlan_ = plan; }
  const RoutedPatrolLoop &loopPlan() const { return loopPlan_; }
  void noteStop(const std::string &reason) { lastStop_ = reason; }
  static constexpr uint64_t kTickGapMs = 1500;
  uint64_t heartbeat(uint64_t now) {
    if(stoppedAt_) return 0;
    uint64_t gap = 0;
    if (lastHeartbeatAt_ && now >= lastHeartbeatAt_)
      gap = now - lastHeartbeatAt_;
    lastHeartbeatAt_ = now;
    if (gap > kTickGapMs) {
      ++tickGaps_;
      if (gap > maxTickGapMs_)
        maxTickGapMs_ = gap;
      event(now, "tick-gap",
            "movement update gap_ms=" + std::to_string(gap));
    }
    return gap;
  }
  int tickGaps() const { return tickGaps_; }
  uint64_t maxTickGapMs() const { return maxTickGapMs_; }
  uint64_t lastHeartbeatAt() const { return lastHeartbeatAt_; }
  int replans() const { return replans_; }
  int unsticks() const { return unsticks_; }
  int harvests() const { return harvests_; }
  int harvestAttempts() const { return harvestAttempts_; }
  int jumps() const { return jumps_; }
  float distanceMoved() const { return distanceMoved_; }
  uint64_t wHeldTotalMs() const { return wHeldTotalMs_; }

  void event(uint64_t t, const std::string &kind, const std::string &reason) {
    if (!startedAt_) startedAt_ = t;
    if (kind == "stop" && !stoppedAt_) stoppedAt_ = t;
    if(kind=="defense"||kind=="combat"||kind=="stop"||kind=="state"||kind=="harvest-done"||
       kind=="recovery"||kind=="focus"||kind=="replan")
      defenseTrace().record(t,kind,reason);
    events_.push_back({t, kind, reason});
    while (events_.size() > 4096) { ++dropped_; events_.pop_front(); }
    if (kind == "replan")
      ++replans_;
    else if (kind == "unstick")
      ++unsticks_;
    else if (kind == "harvest-done")
      ++harvests_;
    else if (kind == "harvest-attempt")
      ++harvestAttempts_;
    else if (kind == "jump") {
      ++jumps_;
      ++unsticks_;
    } else if (kind == "stop")
      lastStop_ = reason;
  }

  void route(uint64_t t, const std::string &kind, const RouteResult &r) {
    routes_.push_back({t, kind, r});
    while (routes_.size() > 80)
      routes_.pop_front();
  }

  MovementTickSample tick(MovementTickSample s) {
    if (lastTickAt_ && s.t >= lastTickAt_)
      s.dt = s.t - lastTickAt_;
    lastTickAt_ = s.t;
    if (havePos_) {
      const float step = std::hypot(s.pos.x - lastPos_.x, s.pos.y - lastPos_.y);
      distanceMoved_ += step;
      if (s.dt > 0)
        s.speed = step / (float(s.dt) / 1000.f);
    }
    lastPos_ = s.pos;
    havePos_ = true;
    if (s.w) {
      if (!wHeldSince_)
        wHeldSince_ = s.t;
      s.wHeldMs = s.t - wHeldSince_;
      wHeldTotalMs_ += s.dt;
    } else {
      wHeldSince_ = 0;
      s.wHeldMs = 0;
    }
    const uint64_t now = s.t;
    for (auto &window : harvestWindows_) {
      if (s.t <= window.closeAt)
        window.ticks.push_back(s);
    }
    ticks_.push_back(s);
    while (!ticks_.empty() && now >= ticks_.front().t &&
           (now - ticks_.front().t > kWindowMs || ticks_.size() > 6000))
      ticks_.pop_front();
    return s;
  }

  uint64_t durationMs() const {
    const uint64_t end = stoppedAt_ ? stoppedAt_ : lastHeartbeatAt_;
    return startedAt_ && end >= startedAt_ ? end-startedAt_ : 0;
  }
  void writeSummary(std::ostream &f, const char *version, const char *sha,
                    const std::string &mode, const std::string &stop) const {
    const std::string stopReason = stop.empty() ? lastStop_ : stop;
    const bool keysNoMove =
        wHeldTotalMs_ > 1500 && distanceMoved_ < 1.0f;
    f << "  \"summary\": {\n"
      << "    \"version\": \"" << version << "\",\n"
      << "    \"git_sha\": \"" << sha << "\",\n"
      << "    \"mode\": \"" << esc(mode.empty() ? mode_ : mode) << "\",\n"
      << "    \"stop_reason\": \"" << esc(stopReason) << "\",\n"
      << "    \"run_start_ms\": " << startedAt_ << ",\n"
      << "    \"run_stop_ms\": " << stoppedAt_ << ",\n"
      << "    \"duration_ms\": " << durationMs() << ",\n"
      << "    \"events_dropped\": " << dropped_ << ",\n"
      << "    \"harvests_per_hour\": "
      << (durationMs() ? 3600000.0*harvests_/durationMs() : 0.) << ",\n"
      << "    \"distance_moved_yd\": " << distanceMoved_ << ",\n"
      << "    \"w_held_ms\": " << wHeldTotalMs_ << ",\n"
      << "    \"keys_sent_but_not_moving\": " << (keysNoMove ? "true" : "false")
      << ",\n"
      << "    \"replans\": " << replans_ << ",\n"
      << "    \"unsticks\": " << unsticks_ << ",\n"
      << "    \"harvests\": " << harvests_ << ",\n"
      << "    \"harvest_attempts\": " << harvestAttempts_ << ",\n"
      << "    \"jumps\": " << jumps_ << ",\n"
      << "    \"tick_gaps\": " << tickGaps_ << ",\n"
      << "    \"max_tick_gap_ms\": " << maxTickGapMs_ << ",\n"
      << "    \"last_heartbeat_ms\": " << lastHeartbeatAt_ << ",\n"
      << "    \"loop_complete\": " << (loopPlan_.complete ? "true" : "false")
      << ",\n"
      << "    \"loop_drawn_yd\": " << loopPlan_.drawnLength << ",\n"
      << "    \"loop_routed_yd\": " << loopPlan_.routedLength << ",\n"
      << "    \"loop_tiles_loaded\": " << loopPlan_.tilesLoaded << ",\n"
      << "    \"loop_tiles_needed\": " << loopPlan_.tilesNeeded << ",\n"
      << "    \"loop_message\": \"" << esc(loopPlan_.message) << "\",\n"
      << "    \"loop_legs\": [";
    for (size_t i = 0; i < loopPlan_.legs.size(); ++i) {
      const auto &leg = loopPlan_.legs[i];
      if (i)
        f << ',';
      f << "\n      {\"from\":[" << leg.from.x << ',' << leg.from.y << ','
        << leg.from.z << "],\"to\":[" << leg.to.x << ',' << leg.to.y << ','
        << leg.to.z << "],\"straight\":" << leg.straight
        << ",\"path\":" << leg.pathLength << ",\"vertices\":" << leg.vertices
        << ",\"complete\":" << (leg.complete ? "true" : "false")
        << ",\"partial\":" << (leg.partial ? "true" : "false")
        << ",\"end_to_goal\":" << leg.endToGoal
        << ",\"tiles_loaded\":" << leg.tilesLoaded
        << ",\"tiles_needed\":" << leg.tilesNeeded << ",\"clearance\":\""
        << esc(leg.clearanceTier) << "\",\"clamps\":\"" << esc(leg.clamps)
        << "\",\"message\":\"" << esc(leg.message) << "\"}";
    }
    if (!loopPlan_.legs.empty())
      f << '\n' << "    ";
    f << "],\n    \"last_events\": [";
    const size_t n = events_.size();
    const size_t start = n > 10 ? n - 10 : 0;
    for (size_t i = start; i < n; ++i) {
      if (i > start)
        f << ',';
      f << "{\"t\":" << events_[i].t << ",\"kind\":\"" << esc(events_[i].kind)
        << "\",\"reason\":\"" << esc(events_[i].reason) << "\"}";
    }
    f << "]\n  }";
  }

  void beginHarvestWindow(uint64_t callAt) {
    HarvestTickWindow window;
    window.callAt = callAt;
    window.closeAt = callAt + 500;
    for (const auto &tick : ticks_)
      if (callAt >= tick.t && callAt - tick.t <= 1000)
        window.ticks.push_back(tick);
    harvestWindows_.push_back(std::move(window));
    if (harvestWindows_.size() > 12)
      harvestWindows_.erase(harvestWindows_.begin());
  }

  void writeHarvestWindows(std::ostream &f) const {
    f << "  \"harvest_tick_windows\": [";
    for (size_t w = 0; w < harvestWindows_.size(); ++w) {
      if (w)
        f << ',';
      f << "\n    {\"call_t\":" << harvestWindows_[w].callAt << ",\"ticks\":[";
      const auto &ticks = harvestWindows_[w].ticks;
      for (size_t i = 0; i < ticks.size(); ++i) {
        if (i)
          f << ',';
        f << "{\"t\":" << ticks[i].t << ",\"speed\":" << ticks[i].speed
          << ",\"pos\":[" << ticks[i].pos.x << ',' << ticks[i].pos.y << ','
          << ticks[i].pos.z << "],\"state\":\"" << esc(ticks[i].state) << "\"}";
      }
      f << "]}";
    }
    if (!harvestWindows_.empty())
      f << '\n' << "  ";
    f << "]";
  }

  void writeTicks(std::ostream &f) const {
    f << "  \"movement_ticks\": [";
    for (size_t i = 0; i < ticks_.size(); ++i) {
      const auto &s = ticks_[i];
      if (i)
        f << ',';
      f << "\n    {\"t\":" << s.t << ",\"dt\":" << s.dt << ",\"state\":\""
        << esc(s.state) << "\",\"pos\":[" << s.pos.x << ',' << s.pos.y << ','
        << s.pos.z << "],\"facing\":" << s.facing << ",\"speed\":" << s.speed
        << ",\"waypoint\":" << s.waypoint << ",\"aim\":[" << s.aim.x << ','
        << s.aim.y << ',' << s.aim.z << "],\"heading_error\":" << s.headingError
        << ",\"w\":" << (s.w ? "true" : "false")
        << ",\"a\":" << (s.a ? "true" : "false")
        << ",\"d\":" << (s.d ? "true" : "false")
        << ",\"jump\":" << (s.jump ? "true" : "false")
        << ",\"right_click\":" << (s.rightClick ? "true" : "false")
        << ",\"w_held_ms\":" << s.wHeldMs << ",\"forward_gate\":\""
        << esc(s.forwardGate) << "\",\"unstick_attempts\":" << s.unstickAttempts
        << ",\"stall_ms\":" << s.stallMs << ",\"stall_disp\":" << s.stallDisp
        << ",\"replans\":" << s.replanCount << ",\"replan_reason\":\""
        << esc(s.replanReason) << "\",\"vmap_hit\":\"" << esc(s.vmapHit)
        << "\",\"vmap_jumpable\":" << (s.vmapJumpable ? "true" : "false")
        << ",\"turn_method\":\"" << esc(s.turnMethod) << "\",\"facing_delta\":"
        << s.facingDelta
        << ",\"vmap_distance\":" << s.vmapDistance << ",\"vmap_point\":["
        << s.vmapPoint.x << ',' << s.vmapPoint.y << ',' << s.vmapPoint.z
        << "],\"swimming\":" << (s.swimming ? "true" : "false")
        << ",\"loop_s\":" << s.loopS << ",\"snap_dist\":" << s.snapDist
        << ",\"lateral\":" << s.lateralOffset
        << ",\"mounted\":" << (s.mounted ? "true" : "false")
        << ",\"casting\":" << (s.casting ? "true" : "false")
        << ",\"channeling\":" << (s.channeling ? "true" : "false")
        << ",\"loot_open\":" << (s.lootOpen ? "true" : "false")
        << ",\"target_present\":" << (s.targetPresent ? "true" : "false")
        << ",\"saw_cast\":" << (s.sawCast ? "true" : "false")
        << ",\"flying\":" << (s.flying ? "true" : "false")
        << ",\"can_fly\":" << (s.canFly ? "true" : "false")
        << ",\"falling\":" << (s.falling ? "true" : "false")
        << ",\"pitch\":" << s.pitch
        << ",\"flight_state\":\"" << esc(s.flightState) << "\""
        << ",\"dist3d\":" << s.dist3d
        << ",\"ascend\":" << (s.ascend ? "true" : "false")
        << ",\"descend\":" << (s.descend ? "true" : "false")
        << ",\"spatial_probe\":\"" << esc(s.spatialProbe)
        << "\",\"spatial_source\":\"" << esc(s.spatialSource)
        << "\",\"terrain_status\":\"" << esc(s.terrainStatus)
        << "\",\"terrain_z\":" << s.terrainZ
        << ",\"plan_ms\":" << s.planMs
        << ",\"plan_expanded\":" << s.planExpanded
        << ",\"plan_direct\":" << (s.planDirect ? "true" : "false")
        << ",\"corridor_cached\":" << (s.corridorCached ? "true" : "false")
        << "}";
    }
    if (!ticks_.empty())
      f << '\n' << "  ";
    f << "]";
  }

  void writeEvents(std::ostream &f) const {
    f << "  \"movement_events\": [";
    for (size_t i = 0; i < events_.size(); ++i) {
      if (i)
        f << ',';
      f << "\n    {\"t\":" << events_[i].t << ",\"kind\":\""
        << esc(events_[i].kind) << "\",\"reason\":\"" << esc(events_[i].reason)
        << "\"}";
    }
    if (!events_.empty())
      f << '\n' << "  ";
    f << "]";
  }

  void writeRoutes(std::ostream &f) const {
    f << "  \"route_requests\": [";
    for (size_t i = 0; i < routes_.size(); ++i) {
      const auto &s = routes_[i];
      const auto &r = s.route;
      if (i)
        f << ',';
      f << "\n    {\"t\":" << s.t << ",\"kind\":\"" << esc(s.kind)
        << "\",\"start\":[" << r.requestedStart.x << ',' << r.requestedStart.y
        << ',' << r.requestedStart.z << "],\"goal\":[" << r.requestedGoal.x
        << ',' << r.requestedGoal.y << ',' << r.requestedGoal.z
        << "],\"straight\":" << r.straightDistance
        << ",\"path\":" << r.distance << ",\"vertices\":" << r.vertexCount
        << ",\"complete\":" << (r.complete ? "true" : "false")
        << ",\"partial\":" << (r.partial ? "true" : "false")
        << ",\"end\":[" << r.pathEnd.x << ',' << r.pathEnd.y << ',' << r.pathEnd.z
        << "],\"end_to_goal\":" << r.endToGoal
        << ",\"tiles_loaded\":" << r.tilesLoaded
        << ",\"tiles_needed\":" << r.tilesNeeded
        << ",\"tiles_loaded_corridor\":" << r.tilesLoadedAlongCorridor
        << ",\"corridor_margin\":" << r.corridorMargin << ",\"clamps\":\""
        << esc(r.clamps) << "\",\"clearance\":\"" << esc(r.clearanceTier)
        << "\",\"message\":\"" << esc(r.message) << "\",\"water_legs\":"
        << r.waterLegs << ",\"water_yards\":" << r.waterYards
        << ",\"goal_underwater\":" << (r.goalUnderwater ? "true" : "false")
        << ",\"partial_reason\":\"" << esc(r.partialReason) << "\"}";
    }
    if (!routes_.empty())
      f << '\n' << "  ";
    f << "]";
  }
};
