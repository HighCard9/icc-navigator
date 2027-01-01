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

// Keep the native input, focus and accessibility model. Only replace painting.
constexpr COLORREF surface = RGB(37,42,52), edge = RGB(50,56,70),
                   accent = RGB(59,130,246);
HFONT headingFont;
HBRUSH surfaceBrush;
ui::Layout currentLayout;
HWND hoveredControl;

void box(HDC dc, RECT r, COLORREF fill, COLORREF stroke, int radius=7) {
  auto pen = SelectObject(dc,GetStockObject(DC_PEN));
  auto brush = SelectObject(dc,GetStockObject(DC_BRUSH));
  SetDCPenColor(dc,stroke);
  SetDCBrushColor(dc,fill);
  RoundRect(dc,r.left,r.top,r.right,r.bottom,D(radius*2),D(radius*2));
  SelectObject(dc,brush);
  SelectObject(dc,pen);
}
void line(HDC dc, int x, int y, int x2, int y2, COLORREF color, int width=2) {
  auto p = CreatePen(PS_SOLID,std::max(1,D(width)),color);
  auto old = SelectObject(dc,p);
  MoveToEx(dc,x,y,nullptr);
  LineTo(dc,x2,y2);
  SelectObject(dc,old);
  DeleteObject(p);
}
void caption(HDC dc, RECT r, const wchar_t *label, COLORREF color, HFONT face,
             UINT flags=DT_CENTER|DT_SINGLELINE|DT_VCENTER) {
  auto old = SelectObject(dc,face);
  SetBkMode(dc,TRANSPARENT);
  SetTextColor(dc,color);
  DrawTextW(dc,label,-1,&r,flags|DT_NOPREFIX|DT_END_ELLIPSIS);
  SelectObject(dc,old);
}
void drawFace(HWND h,HDC dc) {
  RECT r;
  GetClientRect(h,&r);
  FillRect(dc,&r,panelBrush);
  const int id=GetDlgCtrlID(h), mid=r.bottom/2;
  wchar_t label[2048]{}, type[32]{};
  GetWindowTextW(h,label,2048);
  GetClassNameW(h,type,32);
  const bool enabled=IsWindowEnabled(h), hot=enabled && hoveredControl==h;
  const bool focus=GetFocus()==h;
  const COLORREF ink=enabled ? TEXT : RGB(136,147,166);
  const COLORREF border=focus ? accent : hot ? RGB(88,103,128) : edge;
  if (!_wcsicmp(type,L"STATIC")) {
    const bool heading=id>=SEC_CLIENT && id<=SEC_CONTROLS;
    const bool key=id==LABEL_MOUNT || id==LABEL_INTERACT;
    if (heading || key)
      caption(dc,r,label,TEXT,heading ? headingFont : font,DT_SINGLELINE|DT_VCENTER);
    else {
      RECT bounds=r;
      auto old=SelectObject(dc,smallFont);
      DrawTextW(dc,label,-1,&bounds,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
      SelectObject(dc,old);
      r.top=std::max(0L,(r.bottom-bounds.bottom)/2);
      caption(dc,r,label,id==204 && moving ? (recovering() ? ORANGE : CYAN) : MUTED,
              smallFont,DT_WORDBREAK);
    }
    return;
  }
  if (!_wcsicmp(type,L"COMBOBOX")) {
    box(dc,r,surface,border);
    int x=r.right-D(17);
    line(dc,x-D(4),mid-2,x,mid+2,ink);
    line(dc,x,mid+2,x+D(4),mid-2,ink);
    r.left+=D(11);
    r.right-=D(31);
    caption(dc,r,*label ? label : L"Select a client",*label ? ink : MUTED,font,
            DT_SINGLELINE|DT_VCENTER);
    return;
  }
  const bool pressed=SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED;
  if ((GetWindowLongW(h,GWL_STYLE)&BS_TYPEMASK)==BS_AUTOCHECKBOX) {
    bool on=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;
    RECT square{1,mid-D(8),1+D(16),mid+D(8)};
    COLORREF fill=on ? (enabled ? accent : RGB(57,83,125)) : surface;
    box(dc,square,fill,focus ? TEXT : on ? fill : hot ? accent : RGB(86,97,116),4);
    if (on) {
      line(dc,1+D(4),mid,1+D(7),mid+D(3),ink);
      line(dc,1+D(7),mid+D(3),1+D(12),mid-D(3),ink);
    }
    r.left=D(26);
    caption(dc,r,label,ink,font,DT_VCENTER|DT_SINGLELINE);
    return;
  }
  const bool tab=id>=TAB_GATHER && id<=TAB_DIAG;
  const bool selected=tab && id-TAB_GATHER==selectedTab;
  COLORREF fill=selected ? RGB(33,58,97) : hot ? edge : tab ? PANEL : surface;
  if (id==GATHER)
    fill=enabled ? (hot ? RGB(74,144,255) : accent) : RGB(37,69,118);
  if (pressed) fill=RGB(32,72,134);
  box(dc,r,fill,focus ? accent : selected ? RGB(54,94,157) :
      tab || id==GATHER ? fill : border);
  caption(dc,r,label,selected ? RGB(142,192,255) : tab && !hot ? MUTED :
          id==GATHER && !enabled ? RGB(172,198,236) : ink,
          selected || id==GATHER ? headingFont : font);
}

LRESULT CALLBACK darkProc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
  auto original=reinterpret_cast<WNDPROC>(GetPropW(h,L"NavigatorProc"));
  if (msg==WM_ERASEBKGND) return 1;
  if (msg==WM_PAINT || msg==WM_PRINTCLIENT) {
    PAINTSTRUCT ps{};
    HDC out=msg==WM_PAINT ? BeginPaint(h,&ps) : reinterpret_cast<HDC>(wp);
    RECT r;
    GetClientRect(h,&r);
    HDC dc=CreateCompatibleDC(out);
    auto bmp=CreateCompatibleBitmap(out,r.right,r.bottom);
    auto previous=SelectObject(dc,bmp);
    drawFace(h,dc);
    BitBlt(out,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,previous);
    DeleteObject(bmp);
    DeleteDC(dc);
    if (msg==WM_PAINT) EndPaint(h,&ps);
    return 0;
  }
  if (msg==WM_MOUSEMOVE && hoveredControl!=h) {
    hoveredControl=h;
    TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};
    TrackMouseEvent(&t);
    InvalidateRect(h,nullptr,FALSE);
  }
  if (msg==WM_MOUSELEAVE && hoveredControl==h) hoveredControl=nullptr;
  auto result=CallWindowProcW(original,h,msg,wp,lp);
  switch(msg) {
  case WM_MOUSELEAVE: case WM_ENABLE: case WM_SETFOCUS: case WM_KILLFOCUS:
  case WM_SETTEXT: case BM_SETCHECK: case BM_SETSTATE: case CB_SETCURSEL:
  case CB_RESETCONTENT: case WM_LBUTTONUP: case WM_KEYUP: case WM_LBUTTONDOWN:
    InvalidateRect(h,nullptr,FALSE);
    break;
  case WM_NCDESTROY: RemovePropW(h,L"NavigatorProc"); break;
  }
  return result;
}
RECT zoomBar(RECT rc) {
  return {rc.right-D(170),D(16),rc.right-D(16),D(54)};
}
void drawZoom(HDC dc,RECT rc) {
  RECT bar=zoomBar(rc);
  box(dc,bar,PANEL,edge,12);
  const int y=(bar.top+bar.bottom)/2;
  for (int x : {int(bar.left)+D(19),int(bar.right)-D(19)}) {
    line(dc,x-D(5),y,x+D(5),y,TEXT);
    if (x>bar.left+D(40)) line(dc,x,y-D(5),x,y+D(5),TEXT);
  }
  InflateRect(&bar,-D(38),0);
  for (int x : {bar.left,bar.right})
    line(dc,x,y-D(9),x,y+D(9),edge,1);
  caption(dc,bar,(std::to_wstring(int(viewSpan))+L" yd").c_str(),TEXT,smallFont);
}
