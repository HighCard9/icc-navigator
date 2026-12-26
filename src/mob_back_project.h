#pragma once
#include "mob_back_arc.h"

// Standalone CGCamera projection for the visuals overlay. Matches the 12340
// world-to-screen basis used by Navigator: row 0 forward, row 1 left, row 2 up.
struct MobBackCamera {
  bool valid = false;
  float pos[3]{};
  float mat[9]{};
  float nearClip = 0.2f;
  float farClip = 1000.f;
  float fov = 1.5707963f;
};

struct MobBackScreen {
  float x = 0, y = 0;
  float depth = 0;
  bool projected = false;
};

inline float mobBackDot3(const float *a, const float *b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline float mobBackLen3(const float *a) {
  return std::sqrt(mobBackDot3(a, a));
}

inline bool mobBackCameraValid(const MobBackCamera &cam) {
  if (!cam.valid)
    return false;
  if (!mobBackFinite(cam.pos[0]) || !mobBackFinite(cam.pos[1]) ||
      !mobBackFinite(cam.pos[2]) || !mobBackFinite(cam.fov) ||
      !mobBackFinite(cam.nearClip) || !mobBackFinite(cam.farClip))
    return false;
  if (cam.fov <= 0.1f || cam.fov >= 3.0f || cam.nearClip <= 0.f ||
      cam.farClip <= cam.nearClip)
    return false;
  const float *forward = cam.mat;
  const float *left = cam.mat + 3;
  const float *up = cam.mat + 6;
  const float fl = mobBackLen3(forward), ll = mobBackLen3(left),
              ul = mobBackLen3(up);
  return std::fabs(fl - 1.f) < 0.1f && std::fabs(ll - 1.f) < 0.1f &&
         std::fabs(ul - 1.f) < 0.1f &&
         std::fabs(mobBackDot3(forward, left)) < 0.1f &&
         std::fabs(mobBackDot3(forward, up)) < 0.1f &&
         std::fabs(mobBackDot3(left, up)) < 0.1f;
}

inline float mobBackDepth(const MobBackCamera &cam, MobBackVec3 p) {
  const float diff[3] = {p.x - cam.pos[0], p.y - cam.pos[1], p.z - cam.pos[2]};
  return mobBackDot3(diff, cam.mat);
}

inline bool worldToScreenRaw(const MobBackCamera &cam, MobBackVec3 node,
                             int clientWidth, int clientHeight, float &screenX,
                             float &screenY, float &depth) {
  if (!mobBackCameraValid(cam) || clientWidth <= 0 || clientHeight <= 0)
    return false;
  if (!mobBackFinite(node.x) || !mobBackFinite(node.y) || !mobBackFinite(node.z))
    return false;
  const float diff[3] = {node.x - cam.pos[0], node.y - cam.pos[1],
                         node.z - cam.pos[2]};
  const float *forward = cam.mat;
  const float *left = cam.mat + 3;
  const float *up = cam.mat + 6;
  depth = mobBackDot3(diff, forward);
  if (!(depth > cam.nearClip))
    return false;
  const float side = mobBackDot3(diff, left);
  const float rise = mobBackDot3(diff, up);
  const float aspect = float(clientWidth) / float(clientHeight);
  const float fovY = cam.fov * 0.6f;
  const float tanFovY = std::tan(fovY * 0.5f);
  const float tanFovX = tanFovY * aspect;
  if (!(tanFovY > 0.f) || !(tanFovX > 0.f) || !mobBackFinite(tanFovX) ||
      !mobBackFinite(tanFovY))
    return false;
  const float ndcX = -side / (depth * tanFovX);
  const float ndcY = rise / (depth * tanFovY);
  screenX = (clientWidth * 0.5f) * (1.0f + ndcX);
  screenY = (clientHeight * 0.5f) * (1.0f - ndcY);
  return mobBackFinite(screenX) && mobBackFinite(screenY);
}

inline MobBackVec3 lerpVec(MobBackVec3 a, MobBackVec3 b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

// Clip a world segment to the camera near plane. Returns false when both
// endpoints sit behind the camera so a projected line cannot stretch.
inline bool clipSegmentNearCamera(const MobBackCamera &cam, MobBackVec3 a,
                                  MobBackVec3 b, MobBackVec3 &outA,
                                  MobBackVec3 &outB) {
  if (!mobBackCameraValid(cam))
    return false;
  const float nearClip = cam.nearClip;
  const float da = mobBackDepth(cam, a);
  const float db = mobBackDepth(cam, b);
  const bool aFront = da > nearClip;
  const bool bFront = db > nearClip;
  if (!aFront && !bFront)
    return false;
  outA = a;
  outB = b;
  if (aFront && bFront)
    return true;
  const float denom = db - da;
  if (std::fabs(denom) < 1e-6f)
    return false;
  const float t = (nearClip + 0.001f - da) / denom;
  if (t < 0.f || t > 1.f)
    return false;
  const MobBackVec3 hit = lerpVec(a, b, t);
  if (!aFront)
    outA = hit;
  else
    outB = hit;
  return true;
}

inline int clipTriangleNearCamera(const MobBackCamera &cam, MobBackVec3 in[3],
                                  MobBackVec3 out[4]) {
  if (!mobBackCameraValid(cam))
    return 0;
  const float nearClip = cam.nearClip;
  int count = 0;
  for (int i = 0; i < 3; ++i) {
    const MobBackVec3 cur = in[i];
    const MobBackVec3 next = in[(i + 1) % 3];
    const float dc = mobBackDepth(cam, cur);
    const float dn = mobBackDepth(cam, next);
    const bool curFront = dc > nearClip;
    const bool nextFront = dn > nearClip;
    if (curFront && count < 4)
      out[count++] = cur;
    if (curFront != nextFront) {
      const float denom = dn - dc;
      if (std::fabs(denom) >= 1e-6f) {
        const float t = (nearClip + 0.001f - dc) / denom;
        if (t >= 0.f && t <= 1.f && count < 4)
          out[count++] = lerpVec(cur, next, t);
      }
    }
  }
  return count >= 3 ? count : 0;
}

inline bool projectClippedPoint(const MobBackCamera &cam, MobBackVec3 p,
                                int clientWidth, int clientHeight,
                                MobBackScreen &screen) {
  screen = {};
  float depth = 0;
  if (!worldToScreenRaw(cam, p, clientWidth, clientHeight, screen.x, screen.y,
                        depth))
    return false;
  screen.depth = depth;
  screen.projected = true;
  return true;
}
