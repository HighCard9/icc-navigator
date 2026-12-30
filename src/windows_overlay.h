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
#include "camera.h"
#include "flame_trails.h"
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

// An external, click-through surface. No renderer hooks or client writes.
class GameOverlay {
  HWND window_ = nullptr, game_ = nullptr;
  HDC dc_ = nullptr;
  HBITMAP bitmap_ = nullptr;
  HGDIOBJ previous_ = nullptr;
  void *pixels_ = nullptr;
  int width_ = 0, height_ = 0;
  ULONG_PTR token_ = 0;
  static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST)
      return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE)
      return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND)
      return 1;
    return DefWindowProcW(h, m, w, l);
  }
  void releaseSurface() {
    if (dc_ && previous_)
      SelectObject(dc_, previous_);
    if (bitmap_)
      DeleteObject(bitmap_);
    if (dc_)
      DeleteDC(dc_);
    dc_ = nullptr;
    bitmap_ = nullptr;
    previous_ = nullptr;
    pixels_ = nullptr;
    width_ = height_ = 0;
  }
  bool surface(int w, int h) {
    if (dc_ && w == width_ && h == height_)
      return true;
    releaseSurface();
    if (w < 100 || h < 100 || w > 8192 || h > 8192 ||
        uint64_t(w) * h > 24000000)
      return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    dc_ = CreateCompatibleDC(nullptr);
    bitmap_ =
        CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &pixels_, nullptr, 0);
    if (!dc_ || !bitmap_ || !pixels_) {
      releaseSurface();
      return false;
    }
    previous_ = SelectObject(dc_, bitmap_);
    width_ = w;
    height_ = h;
    return true;
  }

public:
  std::string status = "Overlay off.";
  overlay::Camera camera;
  ~GameOverlay() { shutdown(); }
  void hide(const std::string &reason) {
    if (window_)
      ShowWindow(window_, SW_HIDE);
    status = reason;
  }
  void shutdown() {
    if (window_)
      DestroyWindow(window_);
    window_ = game_ = nullptr;
    releaseSurface();
    if (token_)
      Gdiplus::GdiplusShutdown(token_);
    token_ = 0;
  }
  std::string windowDiagnostics = "Window lookup not run.";
  HWND findWindow(DWORD pid) {
    struct Search {
      DWORD pid;
      HWND known = nullptr, fallback = nullptr;
      int knownCount = 0, fallbackCount = 0, total = 0;
      std::string details;
    } s{pid};
    EnumWindows(
        [](HWND h, LPARAM p) -> BOOL {
          auto &s = *reinterpret_cast<Search *>(p);
          DWORD pid = 0;
          GetWindowThreadProcessId(h, &pid);
          if (pid != s.pid)
            return TRUE;
          ++s.total;
          wchar_t name[128]{};
          GetClassNameW(h, name, 128);
          const std::wstring cls(name);
          RECT r{};
          const bool rect = GetClientRect(h, &r);
          const bool visible = IsWindowVisible(h), minimized = IsIconic(h);
          const bool owned = GetWindow(h, GW_OWNER) != nullptr;
          if (s.total <= 8) {
            if (!s.details.empty())
              s.details += "; ";
            s.details += std::string(cls.begin(), cls.end()) +
                         " visible=" + std::to_string(visible) +
                         " minimized=" + std::to_string(minimized) +
                         " owned=" + std::to_string(owned) +
                         " size=" + std::to_string(r.right) + "x" +
                         std::to_string(r.bottom);
          }
          // Stock renderer names end in D3d, D3d9Ex or OpenGl.
          // Always bind to the selected PID; never find a global title match.
          if (!owned && cls.rfind(L"GxWindowClass", 0) == 0) {
            s.known = h;
            ++s.knownCount;
          }
          if (!owned && visible && rect && r.right >= 100 && r.bottom >= 100) {
            s.fallback = h;
            ++s.fallbackCount;
          }
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&s));
    windowDiagnostics = "PID " + std::to_string(pid) + " | " + s.details;
    if (s.knownCount == 1)
      return s.known;
    if (s.knownCount == 0 && s.fallbackCount == 1)
      return s.fallback;
    hide(s.knownCount > 1 || s.fallbackCount > 1
             ? "Multiple possible WoW windows for the selected PID. Export "
               "diagnostics."
             : "No WoW game window found for the selected PID. "
               "Refresh/re-attach or export diagnostics.");
    return nullptr;
  }
  void render(HWND game, const overlay::Camera &c, const ClientState &player,
              const NearbySnapshot *snapshot,
              const std::vector<FlameTrailSegment> &trails, uint64_t now,
              uint64_t lifetime, float range, bool npcs,
              const std::vector<Position> &path, const std::wstring &action) {
    camera = c;
    if (!game)
      return; // findWindow already hid the overlay and explained why.
    if (!IsWindow(game)) {
      hide("Selected WoW window closed; re-attach the client.");
      return;
    }
    if (IsIconic(game)) {
      hide("Selected WoW window is minimized. Restore that client.");
      return;
    }
    if (!IsWindowVisible(game)) {
      hide("Selected WoW window is hidden.");
      return;
    }
    if (!player.valid || !c.valid) {
      hide(player.valid ? c.message : "Waiting for in-world character.");
      return;
    }
    RECT rect{};
    POINT origin{};
    if (!GetClientRect(game, &rect) || !ClientToScreen(game, &origin)) {
      hide("Cannot locate game viewport.");
      return;
    }
    int w = rect.right, h = rect.bottom;
    if (!h || std::abs(float(w) / h - c.aspect) > .04f * c.aspect) {
      hide("Viewport mismatch: use the standard full-window WorldFrame.");
      return;
    }
    if (!token_) {
      Gdiplus::GdiplusStartupInput input;
      if (Gdiplus::GdiplusStartup(&token_, &input, nullptr) != Gdiplus::Ok) {
        hide("Could not start overlay graphics.");
        return;
      }
    }
    if (game_ != game || !IsWindow(window_)) {
      if (window_)
        DestroyWindow(window_);
      WNDCLASSW cls{};
      cls.hInstance = GetModuleHandleW(nullptr);
      cls.lpfnWndProc = proc;
      cls.lpszClassName = L"ICCWorldOverlay";
      RegisterClassW(&cls);
      window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT |
                                    WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                cls.lpszClassName, L"ICC range overlay",
                                WS_POPUP, origin.x, origin.y, w, h, game,
                                nullptr, cls.hInstance, nullptr);
      game_ = game;
    }
    if (!window_ || !surface(w, h)) {
      hide("Could not allocate overlay surface.");
      return;
    }
    // Keep immediately above its game, below unrelated foreground windows.
    HWND previous = GetWindow(game, GW_HWNDPREV);
    if (previous != window_)
      SetWindowPos(window_, previous ? previous : HWND_TOP, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    std::memset(pixels_, 0, size_t(w) * h * 4);
    {
      Gdiplus::Bitmap surface(w, h, w * 4, PixelFormat32bppPARGB,
                              static_cast<BYTE *>(pixels_));
      Gdiplus::Graphics g(&surface);
      g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
      g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
      using Gdiplus::Color;
      auto line = [&](Position a, Position b, Color color, float width = 2) {
        overlay::ScreenPoint pa, pb;
        a.z += .08f;
        b.z += .08f;
        if (!overlay::projectLine(c, a, b, w, h, pa, pb))
          return;
        Gdiplus::Pen glow(Color(45, color.GetR(), color.GetG(), color.GetB()),
                          width + 3);
        Gdiplus::Pen pen(color, width);
        g.DrawLine(&glow, pa.x, pa.y, pb.x, pb.y);
        g.DrawLine(&pen, pa.x, pa.y, pb.x, pb.y);
      };
      auto ring = [&](Position p, float r, Color color, bool dashed = false) {
        for (int i = 0; i < 96; ++i) {
          if (dashed && (i / 3) % 2)
            continue;
          float a = i * 6.2831853f / 96, b = (i + 1) * 6.2831853f / 96;
          line({p.x + r * std::cos(a), p.y + r * std::sin(a), p.z},
               {p.x + r * std::cos(b), p.y + r * std::sin(b), p.z}, color);
        }
      };
      Gdiplus::Font textFont(L"Segoe UI", 13, Gdiplus::FontStyleRegular,
                             Gdiplus::UnitPixel);
      auto label = [&](Position p, const std::wstring &text, Color color) {
        overlay::ScreenPoint q;
        p.z += .5f;
        if (!overlay::project(c, p, w, h, q))
          return;
        Gdiplus::SolidBrush shadow(Color(230, 8, 15, 24)), ink(color);
        g.DrawString(text.c_str(), -1, &textFont,
                     Gdiplus::PointF(q.x + 9, q.y + 1), &shadow);
        g.DrawString(text.c_str(), -1, &textFont, Gdiplus::PointF(q.x + 8, q.y),
                     &ink);
      };
      ring(player.position, range, Color(210, 64, 224, 207));
      ring(player.position, .45f, Color(240, 230, 248, 255));
      // Inferred flame footprint: 3 yd half-width, with age-coded side rails.
      // No line is joined across separate emitters or expired history gaps.
      size_t drawn = 0;
      const auto drawStart = GetTickCount64();
      std::unordered_set<uint64_t> trailLabels;
      for (auto it = trails.rbegin(); it != trails.rend(); ++it) {
        const auto &s = *it;
        if (++drawn > 512 || GetTickCount64() - drawStart > 12)
          break;
        if (!lifetime || now < s.toMs || now - s.toMs >= lifetime ||
            std::abs(s.to.z - player.position.z) > 8)
          continue;
        float dx = s.to.x - s.from.x, dy = s.to.y - s.from.y;
        float length = std::hypot(dx, dy);
        BYTE alpha = BYTE(55 + 175 * (1.0 - double(now - s.toMs) / lifetime));
        Color color(alpha, 100, 186, 255);
        if (trailLabels.size() < 6 && trailLabels.insert(s.emitter).second) {
          wchar_t remaining[48]{};
          swprintf(remaining, 48, L"Trail ~%.1fs",
                   double(lifetime - (now - s.toMs)) / 1000);
          label(s.to, remaining, Color(210, 145, 209, 255));
        }
        if (length < .01f) {
          ring(s.to, 3, color, true);
          continue;
        }
        float ox = -dy / length * 3, oy = dx / length * 3;
        Position a{s.from.x + ox, s.from.y + oy, s.from.z};
        Position b{s.to.x + ox, s.to.y + oy, s.to.z};
        Position d{s.from.x - ox, s.from.y - oy, s.from.z};
        Position e{s.to.x - ox, s.to.y - oy, s.to.z};
        overlay::ScreenPoint q[4];
        if (overlay::project(c, a, w, h, q[0]) &&
            overlay::project(c, b, w, h, q[1]) &&
            overlay::project(c, e, w, h, q[2]) &&
            overlay::project(c, d, w, h, q[3])) {
          Gdiplus::PointF points[4];
          for (int i = 0; i < 4; ++i)
            points[i] = {q[i].x, q[i].y};
          Gdiplus::SolidBrush fill(Color(BYTE(alpha / 7), 100, 186, 255));
          g.FillPolygon(&fill, points, 4);
        }
        line(a, b, color, 1.5f);
        line(d, e, color, 1.5f);
      }
      size_t count = 0, flameLabels = 0;
      if (snapshot)
        for (const auto &o : snapshot->objects) {
          if (!o.positioned || std::abs(o.position.z - player.position.z) > 8 ||
              objectDistanceSquared(o.position, player.position) > 100 * 100)
            continue;
          if (o.coldflame()) {
            ring(o.position, .6f, Color(210, 120, 205, 255));
            if (flameLabels++ < 8)
              label(o.position, L"Coldflame emitter",
                    Color(230, 160, 218, 255));
          } else if (o.entry == 36612) {
            // Range estimate matches a standard-sized player's melee reach;
            // it does not assert spell-specific range or immunity during Storm.
            if (o.bossStateValid) {
              ring(o.position, std::max(5.f, o.combatReach + 2.8333f),
                   Color(200, 255, 184, 85), true);
              label(o.position,
                    o.boneStorm ? L"BONE STORM | melee estimate"
                                : L"Marrowgar | melee estimate",
                    Color(245, 255, 197, 110));
            }
          } else if (npcs && count < 12 && o.combatReach > 0 &&
                     objectDistanceSquared(o.position, player.position) <
                         45 * 45) {
            ++count;
            ring(o.position, std::max(5.f, o.combatReach + 2.8333f),
                 Color(125, 255, 181, 100), true);
            label(o.position,
                  L"NPC " + std::to_wstring(o.entry) + L" | melee estimate",
                  Color(195, 255, 195, 125));
          }
        }
      for (size_t i = 1; i < path.size() && i < 128; ++i)
        line(path[i - 1], path[i], Color(245, 110, 255, 161), 3);
      if (!path.empty()) {
        ring(path.back(), .8f, Color(245, 110, 255, 161));
        label(path.back(), L"MOVE HERE", Color(250, 155, 255, 190));
      }
      // Small persistent legend makes estimates distinguishable from readings.
      Gdiplus::SolidBrush panel(Color(195, 13, 23, 35));
      const int panelWidth = std::min(570, w - 36);
      g.FillRectangle(&panel, 18, 18, panelWidth, 96);
      Gdiplus::SolidBrush white(Color(245, 230, 242, 255));
      std::wstring legend = L"ICC  |  " + std::to_wstring(int(range)) +
                            L" yd guide   /   dashed: estimated melee\nBlue: "
                            L"estimated Coldflame, " +
                            std::to_wstring(lifetime / 1000) +
                            L"s history   /   green: movement\n" +
                            (snapshot ? action.substr(0, 100)
                                      : L"Waiting for fresh nearby scan...");
      g.DrawString(legend.c_str(), -1, &textFont,
                   Gdiplus::RectF(30, 27, float(panelWidth - 24), 82), nullptr,
                   &white);
      g.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT source{};
    SIZE size{w, h};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(window_, nullptr, &origin, &size, dc_, &source, 0,
                             &blend, ULW_ALPHA)) {
      hide("Overlay present failed (Windows " + std::to_string(GetLastError()) +
           ").");
      return;
    }
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    status = snapshot
                 ? "Overlay live; dashed ranges and Coldflame are estimates."
                 : "Overlay live; waiting for fresh nearby scan.";
  }
};
