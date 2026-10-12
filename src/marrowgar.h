#pragma once
#include "flame_trails.h"
#include "movement.h"
#include <functional>
#include <queue>

namespace marrowgar {
constexpr float flameMargin = 4.0f; // Estimated 3 yd footprint + 1 yd buffer.
inline float distance(Position a, Position b) {
  return RouteFollower::horizontal(a, b);
}
inline float pointSegment(Position p, Position a, Position b) {
  float dx = b.x - a.x, dy = b.y - a.y, n = dx * dx + dy * dy;
  float t = n > 0.0001f ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / n,
                                     0.f, 1.f)
                        : 0;
  return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}
struct Hazards {
  std::vector<FlameTrailSegment> lines;
  explicit Hazards(std::vector<FlameTrailSegment> trails, uint64_t now)
      : lines(std::move(trails)) {
    // Short prediction only from recently observed motion, never NPC facing.
    std::unordered_map<uint64_t, FlameTrailSegment> latest;
    for (auto &s : lines)
      if (s.toMs > s.fromMs && now >= s.toMs && now - s.toMs < 600)
        if (!latest.count(s.emitter) || latest[s.emitter].toMs < s.toMs)
          latest[s.emitter] = s;
    for (auto &entry : latest) {
      auto s = entry.second;
      float len = distance(s.from, s.to),
            seconds = float(s.toMs - s.fromMs) / 1000;
      if (len < .1f || seconds <= 0)
        continue;
      float extra = std::min(6.f, len / seconds * .6f);
      Position end{s.to.x + (s.to.x - s.from.x) * extra / len,
                   s.to.y + (s.to.y - s.from.y) * extra / len, s.to.z};
      lines.push_back({s.emitter, now, now, s.to, end});
    }
  }
  bool pointClear(Position p) const {
    for (auto &s : lines)
      if (std::abs(p.z - s.from.z) < 3 &&
          pointSegment(p, s.from, s.to) < flameMargin)
        return false;
    return true;
  }
  bool segmentClear(Position a, Position b, bool escape = false) const {
    // 0.25 yd sampling with extra half-sample padding bounds missed crossings.
    int count = std::max(1, int(std::ceil(distance(a, b) / .25f)));
    for (auto &s : lines) {
      if (std::abs(a.z - s.from.z) >= 3)
        continue;
      if (std::max(a.x, b.x) + 4.2f < std::min(s.from.x, s.to.x) ||
          std::min(a.x, b.x) - 4.2f > std::max(s.from.x, s.to.x) ||
          std::max(a.y, b.y) + 4.2f < std::min(s.from.y, s.to.y) ||
          std::min(a.y, b.y) - 4.2f > std::max(s.from.y, s.to.y))
        continue;
      float previous = pointSegment(a, s.from, s.to);
      bool leaving = escape && previous < 4.125f;
      for (int i = 1; i <= count; ++i) {
        float t = float(i) / count;
        Position p{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y),
                   a.z + t * (b.z - a.z)};
        float d = pointSegment(p, s.from, s.to);
        if (leaving) {
          if (d + .01f < previous)
            return false;
        } else if (d < 4.125f)
          return false;
        previous = d;
      }
      if (leaving && previous <= pointSegment(a, s.from, s.to) + .05f)
        return false;
    }
    return true;
  }
};
inline const NearbyObject *boss(const NearbySnapshot *s) {
  if (!s)
    return nullptr;
  const NearbyObject *found = nullptr;
  for (auto &o : s->objects)
    if (o.type == 3 && o.entry == 36612 && o.positioned) {
      if (found)
        return nullptr;
      found = &o;
    }
  return found;
}
inline std::string observationError(const NearbySnapshot *scan,
                                    const ClientState &p, uint64_t now) {
  if (!scan || !scan->valid || scan->playerGuid != p.guid ||
      now < scan->timeMs || now - scan->timeMs > 750)
    return "Waiting: fresh nearby observations unavailable.";
  if (!scan->encounterComplete)
    return "Waiting: incomplete boss/flame scan; movement paused.";
  auto b = boss(scan);
  if (!b || !b->bossStateValid)
    return "Waiting: Marrowgar position/aura/health read unavailable.";
  if (!b->health)
    return "Marrowgar is dead.";
  if (!(b->unitFlags & 0x80000))
    return "Waiting: Marrowgar is out of combat.";
  if (distance(p.position, b->position) > 45 ||
      std::abs(p.position.z - b->position.z) > 3)
    return "Waiting: Marrowgar is too far away or on another floor.";
  return {};
}
using Walkable = std::function<bool(Position, Position)>;
struct Plan {
  std::vector<Position> points;
  bool holding = false;
  std::string status;
};
inline bool goodPosition(Position p, const NearbyObject &b,
                         bool holding = false) {
  float d = distance(p, b.position);
  if (b.boneStorm)
    return d >= 4.5f &&
           d <= std::min(12.f, b.combatReach + 2.f) + (holding ? 1.f : 0.f);
  float dot = (p.x - b.position.x) * std::cos(b.facing) +
              (p.y - b.position.y) * std::sin(b.facing);
  return d >= 1.5f && d <= (holding ? 5.f : 4.5f) && dot < -.45f * d;
}
inline Plan plan(Position player, const NearbyObject &b, const Hazards &hazards,
                 const Walkable &walk) {
  Plan result;
  const char *phase = b.boneStorm ? "Bone Storm" : "Normal";
  if (goodPosition(player, b, true) && hazards.pointClear(player)) {
    result.holding = true;
    result.points = {player};
    result.status = std::string(phase) + ": holding; face Marrowgar.";
    return result;
  }
  // Bounded local graph. Every edge checks both navmesh clearance and flames.
  constexpr int width = 33, middle = 16, total = width * width,
                root = middle * width + middle;
  std::array<float, total> costs;
  costs.fill(1e9f);
  std::array<int, total> parent;
  parent.fill(-1);
  std::array<bool, total> done{};
  auto pos = [&](int i) {
    return Position{player.x + 2 * (i % width - middle),
                    player.y + 2 * (i / width - middle), player.z};
  };
  using Node = std::pair<float, int>;
  std::priority_queue<Node, std::vector<Node>, std::greater<Node>> queue;
  costs[root] = 0;
  queue.push({0, root});
  int best = -1;
  float bestScore = 1e9f;
  auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(60);
  while (!queue.empty()) {
    auto [cost, i] = queue.top();
    queue.pop();
    if (done[i])
      continue;
    if (std::chrono::steady_clock::now() > deadline) {
      result.status = "Planning budget exceeded; W released.";
      return result;
    }
    done[i] = true;
    auto p = pos(i);
    if (cost > bestScore)
      break;
    if (i != root && goodPosition(p, b) && hazards.pointClear(p)) {
      float preferred = b.boneStorm ? std::min(8.f, b.combatReach + 1.f) : 3.f;
      float score = cost + 2 * std::abs(distance(p, b.position) - preferred);
      if (score < bestScore) {
        best = i;
        bestScore = score;
      }
    }
    // A trapped start can take a longer monotonic escape edge out of a flame.
    int radius = i == root && !hazards.pointClear(player) ? 4 : 1;
    for (int dy = -radius; dy <= radius; ++dy)
      for (int dx = -radius; dx <= radius; ++dx) {
        if (!dx && !dy)
          continue;
        int x = i % width + dx, y = i / width + dy;
        if (x < 0 || x >= width || y < 0 || y >= width)
          continue;
        int j = y * width + x;
        if (done[j])
          continue;
        auto q = pos(j);
        float next = cost + distance(p, q);
        if (next >= costs[j] || !hazards.pointClear(q) ||
            !hazards.segmentClear(p, q, i == root))
          continue;
        // Do not route through the normal-phase frontal cleave area.
        if (!b.boneStorm) {
          bool front = false;
          int samples = std::max(1, int(distance(p, q) / .5f));
          for (int n = 1; n <= samples; ++n) {
            float t = float(n) / samples;
            Position v{p.x + t * (q.x - p.x), p.y + t * (q.y - p.y), p.z};
            float r = distance(v, b.position);
            float dot = (v.x - b.position.x) * std::cos(b.facing) +
                        (v.y - b.position.y) * std::sin(b.facing);
            if (r < 12 && dot > .3f * r) {
              front = true;
              break;
            }
          }
          if (front)
            continue;
        }
        if (!walk(p, q))
          continue;
        costs[j] = next;
        parent[j] = i;
        queue.push({next, j});
      }
  }
  if (best < 0) {
    result.status = std::string(phase) + ": no clear local path; holding.";
    return result;
  }
  for (int i = best; i >= 0; i = parent[i]) {
    result.points.push_back(pos(i));
    if (i == root)
      break;
  }
  std::reverse(result.points.begin(), result.points.end());
  // Remove grid zigzags only where the full shortcut is validated again.
  std::vector<Position> smooth{player};
  for (size_t i = 0; i + 1 < result.points.size();) {
    size_t next = i + 1;
    for (size_t j = i + 2; j < result.points.size(); ++j) {
      if (!hazards.segmentClear(result.points[i], result.points[j], i == 0) ||
          !walk(result.points[i], result.points[j]))
        break;
      // Keep normal-phase grid edges to preserve the frontal exclusion.
      if (!b.boneStorm)
        break;
      next = j;
    }
    smooth.push_back(result.points[next]);
    i = next;
  }
  result.points = std::move(smooth);
  result.status = std::string(phase) + ": moving to a clear attack position.";
  return result;
}
// Persistent watchdog across replans: replanning cannot reset no-motion time.
class Driver {
  uint64_t previousTime = 0, began = 0, forwardMs = 0, turnMs = 0,
           settleUntil = 0;
  Position previous{}, progress{};
  float lastFacing = 0;
  bool forward = false;

public:
  void begin(const ClientState &s, uint64_t now) {
    previousTime = began = now;
    previous = progress = s.position;
    lastFacing = s.facing;
    forwardMs = turnMs = settleUntil = 0;
    forward = false;
  }
  MotionDecision step(const ClientState &s, uint64_t now, Position target,
                      bool hold) {
    MotionDecision d;
    auto fail = [&](const char *r) {
      d.stopReason = r;
      forward = false;
      return d;
    };
    if (now < previousTime || now - previousTime > 300)
      return fail("DPS update timed out.");
    if (now - began > 600000)
      return fail("10-minute DPS test limit reached.");
    uint64_t dt = now - previousTime;
    if (!validWorldPosition(s.position) || !std::isfinite(s.facing) ||
        distance(previous, s.position) > 2 ||
        std::abs(previous.z - s.position.z) > 3)
      return fail("DPS position jumped or became invalid.");
    if (distance(progress, s.position) > .25f) {
      progress = s.position;
      forwardMs = 0;
    }
    if (std::abs(RouteFollower::angle(s.facing - lastFacing)) > .02f) {
      lastFacing = s.facing;
      turnMs = 0;
    }
    d.headingError = RouteFollower::angle(
        std::atan2(target.y - s.position.y, target.x - s.position.x) -
        s.facing);
    float error = std::abs(d.headingError);
    if (forward && (hold || error > .18f)) {
      forward = false;
      settleUntil = now + 180;
    }
    if (!hold && !forward && now >= settleUntil && error < .065f)
      forward = true;
    d.forward = forward;
    if (now >= settleUntil && error > .04f)
      d.turn = d.headingError > 0 ? 1 : -1;
    if (d.forward)
      forwardMs += dt;
    if (d.turn)
      turnMs += dt;
    if (forwardMs > 3000)
      return fail("DPS forward progress stalled; stopped.");
    if (turnMs > 3000)
      return fail("DPS turning stalled; stopped.");
    previous = s.position;
    previousTime = now;
    return d;
  }
};
} // namespace marrowgar
