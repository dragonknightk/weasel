#include "stdafx.h"
#include <WeaselUI.h>
#include <WeaselProbe.h>
#include <ShellScalingApi.h>
#include "WeaselPanel.h"

#pragma comment(lib, "Shcore.lib")

using namespace weasel;

static UINT GetDefaultDpiForPrewarm() {
  weasel_probe::Scope probe("ui.prewarm.query_dpi");
  RECT rc = {};
  HMONITOR hMonitor = MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
  UINT dpiX = 96, dpiY = 96;
  HRESULT hr = E_FAIL;
  if (hMonitor) {
    hr = GetDpiForMonitor(hMonitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);
  }
  probe.Add(weasel_probe::Format(
      ",\"monitor\":%llu,\"hr\":%ld,\"dpi_x\":%u,\"dpi_y\":%u",
      static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(hMonitor)),
      hr, dpiX, dpiY));
  return dpiX;
}

static bool WarmUpDwrEndDraw(PDWR& pDWR) {
  weasel_probe::Scope probe("ui.prewarm_dwr.end_draw_warmup");
  if (!pDWR || !pDWR->pRenderTarget) {
    probe.Add(",\"ok\":0,\"reason\":\"no_render_target\"");
    return false;
  }

  constexpr int kWidth = 96;
  constexpr int kHeight = 32;
  HDC screen_dc = ::GetDC(NULL);
  HDC mem_dc = screen_dc ? ::CreateCompatibleDC(screen_dc) : NULL;
  HBITMAP bitmap = screen_dc ? ::CreateCompatibleBitmap(screen_dc, kWidth, kHeight)
                             : NULL;
  HGDIOBJ old_bitmap = NULL;
  bool ok = false;
  HRESULT bind_hr = E_FAIL;
  HRESULT layout_hr = E_FAIL;
  HRESULT brush_hr = S_OK;
  HRESULT end_hr = E_FAIL;

  if (mem_dc && bitmap) {
    old_bitmap = ::SelectObject(mem_dc, bitmap);
    RECT rc = {0, 0, kWidth, kHeight};
    {
      weasel_probe::Scope bind_probe("ui.prewarm_dwr.end_draw_warmup.bind_dc");
      bind_hr = pDWR->pRenderTarget->BindDC(mem_dc, &rc);
      bind_probe.Add(weasel_probe::Format(",\"hr\":%ld", bind_hr));
    }
    if (SUCCEEDED(bind_hr)) {
      {
        weasel_probe::Scope begin_probe(
            "ui.prewarm_dwr.end_draw_warmup.begin_draw");
        pDWR->pRenderTarget->BeginDraw();
      }
      if (!pDWR->pBrush) {
        brush_hr = pDWR->CreateBrush(D2D1::ColorF(0, 0, 0, 1));
      } else {
        pDWR->SetBrushColor(D2D1::ColorF(0, 0, 0, 1));
      }
      IDWriteTextFormat1* format = pDWR->pTextFormat.Get();
      if (!format) {
        format = pDWR->pPreeditTextFormat.Get();
      }
      if (format) {
        {
          weasel_probe::Scope layout_probe(
              "ui.prewarm_dwr.end_draw_warmup.create_text_layout");
          layout_hr =
              pDWR->CreateTextLayout(L"warm", 4, format, kWidth, kHeight);
          layout_probe.Add(weasel_probe::Format(",\"hr\":%ld", layout_hr));
        }
        if (SUCCEEDED(layout_hr) && pDWR->pTextLayout) {
          weasel_probe::Scope draw_probe(
              "ui.prewarm_dwr.end_draw_warmup.draw_layout");
          pDWR->DrawTextLayoutAt({0, 0});
        }
      }
      {
        weasel_probe::Scope end_probe(
            "ui.prewarm_dwr.end_draw_warmup.end_draw");
        end_hr = pDWR->pRenderTarget->EndDraw();
        end_probe.Add(weasel_probe::Format(",\"hr\":%ld", end_hr));
      }
      ok = SUCCEEDED(end_hr);
      pDWR->ResetLayout();
    }
  }

  if (old_bitmap) {
    ::SelectObject(mem_dc, old_bitmap);
  }
  if (bitmap) {
    ::DeleteObject(bitmap);
  }
  if (mem_dc) {
    ::DeleteDC(mem_dc);
  }
  if (screen_dc) {
    ::ReleaseDC(NULL, screen_dc);
  }

  probe.Add(weasel_probe::Format(
      ",\"ok\":%d,\"has_screen_dc\":%d,\"has_mem_dc\":%d,"
      "\"has_bitmap\":%d,\"bind_hr\":%ld,\"brush_hr\":%ld,"
      "\"layout_hr\":%ld,\"end_hr\":%ld",
      ok, screen_dc != NULL, mem_dc != NULL, bitmap != NULL, bind_hr,
      brush_hr, layout_hr, end_hr));
  return ok;
}

class weasel::UIImpl {
 public:
  WeaselPanel panel;

  UIImpl(weasel::UI& ui) : panel(ui), shown(false) {
    weasel_probe::Scope probe("ui.impl.constructor.body");
  }
  ~UIImpl() {}
  void Refresh() {
    weasel_probe::Scope probe("ui.impl.refresh");
    if (!panel.IsWindow())
      return;
    if (timer) {
      Hide();
      KillTimer(panel.m_hWnd, AUTOHIDE_TIMER);
      timer = 0;
    }
    panel.Refresh();
  }
  void Show();
  void Hide();
  void ShowWithTimeout(size_t millisec);
  bool IsShown() const { return shown; }

  static VOID CALLBACK OnTimer(_In_ HWND hwnd,
                               _In_ UINT uMsg,
                               _In_ UINT_PTR idEvent,
                               _In_ DWORD dwTime);
  static const int AUTOHIDE_TIMER = 20121220;
  static UINT_PTR timer;
  bool shown;
};

UINT_PTR UIImpl::timer = 0;

void UIImpl::Show() {
  weasel_probe::Scope probe("ui.impl.show");
  if (!panel.IsWindow())
    return;
  panel.ShowWindow(SW_SHOWNA);
  shown = true;
  if (timer) {
    KillTimer(panel.m_hWnd, AUTOHIDE_TIMER);
    timer = 0;
  }
}

void UIImpl::Hide() {
  weasel_probe::Scope probe("ui.impl.hide");
  if (!panel.IsWindow())
    return;
  panel.ShowWindow(SW_HIDE);
  shown = false;
  if (timer) {
    KillTimer(panel.m_hWnd, AUTOHIDE_TIMER);
    timer = 0;
  }
}

void UIImpl::ShowWithTimeout(size_t millisec) {
  if (!panel.IsWindow())
    return;
  DLOG(INFO) << "ShowWithTimeout: " << millisec;
  panel.ShowWindow(SW_SHOWNA);
  shown = true;
  SetTimer(panel.m_hWnd, AUTOHIDE_TIMER, static_cast<UINT>(millisec),
           &UIImpl::OnTimer);
  timer = UINT_PTR(this);
}
VOID CALLBACK UIImpl::OnTimer(_In_ HWND hwnd,
                              _In_ UINT uMsg,
                              _In_ UINT_PTR idEvent,
                              _In_ DWORD dwTime) {
  DLOG(INFO) << "OnTimer:";
  KillTimer(hwnd, idEvent);
  UIImpl* self = (UIImpl*)timer;
  timer = 0;
  if (self) {
    self->Hide();
    self->shown = false;
  }
}

bool UI::Create(HWND parent) {
  weasel_probe::Scope probe(
      "ui.create",
      weasel_probe::Format(
          ",\"parent\":%llu,\"had_impl\":%d",
          static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(parent)),
          pimpl_ != nullptr));
  constexpr DWORD kStyle = WS_POPUP;
  constexpr DWORD kExStyle = WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                             WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
  if (pimpl_) {
    if (pimpl_->panel.IsWindow()) {
      weasel_probe::Scope reuse_probe(
          "ui.create.reuse_existing_window",
          weasel_probe::Format(",\"parent\":%llu,\"hwnd\":%llu",
                               static_cast<unsigned long long>(
                                   reinterpret_cast<UINT_PTR>(parent)),
                               static_cast<unsigned long long>(
                                       reinterpret_cast<UINT_PTR>(
                                           pimpl_->panel.m_hWnd))));
      SetLastError(0);
      LONG_PTR old_parent = ::SetWindowLongPtrW(
          pimpl_->panel.m_hWnd, GWLP_HWNDPARENT,
          reinterpret_cast<LONG_PTR>(parent));
      reuse_probe.Add(weasel_probe::Format(
          ",\"old_parent\":%llu,\"last_error\":%lu",
          static_cast<unsigned long long>(old_parent), GetLastError()));
      probe.Add(weasel_probe::Format(
          ",\"reused_window\":1,\"hwnd\":%llu,\"is_window\":1",
          static_cast<unsigned long long>(
              reinterpret_cast<UINT_PTR>(pimpl_->panel.m_hWnd))));
      return true;
    }
    HWND hwnd = nullptr;
    {
      weasel_probe::Scope create_probe(
          "ui.create.panel_create_existing",
          weasel_probe::Format(",\"parent\":%llu,\"style\":%lu,"
                               "\"ex_style\":%lu,\"is_window_before\":%d",
                               static_cast<unsigned long long>(
                                   reinterpret_cast<UINT_PTR>(parent)),
                               kStyle, kExStyle, pimpl_->panel.IsWindow()));
      hwnd = pimpl_->panel.Create(parent, 0, 0, kStyle, kExStyle, 0U, 0);
      create_probe.Add(weasel_probe::Format(
          ",\"hwnd\":%llu,\"is_window_after\":%d,\"last_error\":%lu",
          static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(hwnd)),
          pimpl_->panel.IsWindow(), hwnd ? 0 : GetLastError()));
    }
    probe.Add(weasel_probe::Format(
        ",\"hwnd\":%llu,\"is_window\":%d",
        static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(hwnd)),
        pimpl_->panel.IsWindow()));
    return true;
  }

  {
    weasel_probe::Scope impl_probe("ui.create.new_impl");
    pimpl_ = new UIImpl(*this);
    impl_probe.Add(weasel_probe::Format(",\"ok\":%d", pimpl_ != nullptr));
  }
  if (!pimpl_)
    return false;

  HWND hwnd = nullptr;
  {
    weasel_probe::Scope create_probe(
        "ui.create.panel_create_new",
        weasel_probe::Format(",\"parent\":%llu,\"style\":%lu,"
                             "\"ex_style\":%lu,\"is_window_before\":%d",
                             static_cast<unsigned long long>(
                                 reinterpret_cast<UINT_PTR>(parent)),
                             kStyle, kExStyle, pimpl_->panel.IsWindow()));
    hwnd = pimpl_->panel.Create(parent, 0, 0, kStyle, kExStyle, 0U, 0);
    create_probe.Add(weasel_probe::Format(
        ",\"hwnd\":%llu,\"is_window_after\":%d,\"last_error\":%lu",
        static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(hwnd)),
        pimpl_->panel.IsWindow(), hwnd ? 0 : GetLastError()));
  }
  probe.Add(weasel_probe::Format(
      ",\"hwnd\":%llu,\"is_window\":%d",
      static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(hwnd)),
      pimpl_->panel.IsWindow()));
  return true;
}

bool UI::Prewarm() {
  weasel_probe::Scope probe(
      "ui.prewarm_dwr",
      weasel_probe::Format(",\"had_impl\":%d,\"had_dwr\":%d",
                           pimpl_ != nullptr, pDWR != nullptr));
  UINT dpi = GetDefaultDpiForPrewarm();
  UINT cached_dpi =
      pDWR ? static_cast<UINT>(pDWR->dpiScaleLayout * 96.0f + 0.5f) : 0;
  bool style_changed = (ostyle_ != style_);
  bool dpi_changed = (cached_dpi != dpi);
  bool need_rebuild = !pDWR || style_changed || dpi_changed;

  if (!need_rebuild) {
    if (!dwr_warm_drawn_) {
      dwr_warm_drawn_ = WarmUpDwrEndDraw(pDWR);
    }
    probe.Add(weasel_probe::Format(
        ",\"rebuilt\":0,\"dpi\":%u,\"cached_dpi\":%u,"
        "\"style_changed\":0,\"dpi_changed\":0,\"warm_drawn\":%d",
        dpi, cached_dpi, dwr_warm_drawn_));
    return true;
  }

  try {
    pDWR.reset();
    dwr_warm_drawn_ = false;
    pDWR = std::make_shared<DirectWriteResources>(style_, dpi);
    if (pDWR && pDWR->pRenderTarget) {
      pDWR->pRenderTarget->SetTextAntialiasMode(
          (D2D1_TEXT_ANTIALIAS_MODE)style_.antialias_mode);
    }
    ostyle_ = style_;
    dwr_warm_drawn_ = WarmUpDwrEndDraw(pDWR);
  } catch (const ComException& e) {
    pDWR.reset();
    dwr_warm_drawn_ = false;
    probe.Add(weasel_probe::Format(
        ",\"rebuilt\":0,\"failed\":1,\"hr\":%ld,\"dpi\":%u,"
        "\"cached_dpi\":%u,\"style_changed\":%d,\"dpi_changed\":%d",
        e.result, dpi, cached_dpi, style_changed, dpi_changed));
    return false;
  } catch (...) {
    pDWR.reset();
    dwr_warm_drawn_ = false;
    probe.Add(weasel_probe::Format(
        ",\"rebuilt\":0,\"failed\":1,\"hr\":0,\"dpi\":%u,"
        "\"cached_dpi\":%u,\"style_changed\":%d,\"dpi_changed\":%d",
        dpi, cached_dpi, style_changed, dpi_changed));
    return false;
  }

  probe.Add(weasel_probe::Format(
      ",\"rebuilt\":1,\"dpi\":%u,\"cached_dpi\":%u,"
      "\"style_changed\":%d,\"dpi_changed\":%d,\"has_dwr\":%d,"
      "\"warm_drawn\":%d",
      dpi, cached_dpi, style_changed, dpi_changed, pDWR != nullptr,
      dwr_warm_drawn_));
  return pDWR != nullptr;
}

void UI::Destroy(bool full) {
  weasel_probe::Scope probe(
      "ui.destroy",
      weasel_probe::Format(",\"full\":%d,\"had_impl\":%d,\"had_dwr\":%d",
                           full, pimpl_ != nullptr, pDWR != nullptr));
  if (pimpl_) {
    // destroy panel
    if (pimpl_->panel.IsWindow()) {
      if (full) {
        pimpl_->panel.DestroyWindow();
        probe.Add(",\"destroyed_window\":1");
      } else {
        pimpl_->Hide();
        probe.Add(",\"hidden_window\":1");
      }
    }
    if (full) {
      delete pimpl_;
      pimpl_ = 0;
      pDWR.reset();
      dwr_warm_drawn_ = false;
    }
  }
}

bool UI::GetIsReposition() {
  if (pimpl_)
    return pimpl_->panel.GetIsReposition();
  else
    return false;
}

void UI::Show() {
  if (pimpl_) {
    pimpl_->Show();
  }
}

void UI::Hide() {
  if (pimpl_) {
    pimpl_->Hide();
  }
}

void UI::ShowWithTimeout(size_t millisec) {
  if (pimpl_) {
    pimpl_->ShowWithTimeout(millisec);
  }
}

bool UI::IsCountingDown() const {
  return pimpl_ && pimpl_->timer != 0;
}

bool UI::IsShown() const {
  return pimpl_ && pimpl_->IsShown();
}

void UI::Refresh() {
  weasel_probe::Scope probe("ui.refresh");
  if (pimpl_) {
    pimpl_->Refresh();
  }
}

void UI::UpdateInputPosition(RECT const& rc) {
  weasel_probe::Scope probe(
      "ui.update_input_position",
      weasel_probe::Format(
          ",\"left\":%ld,\"top\":%ld,\"right\":%ld,\"bottom\":%ld", rc.left,
          rc.top, rc.right, rc.bottom));
  if (pimpl_ && pimpl_->panel.IsWindow()) {
    pimpl_->panel.MoveTo(rc);
  }
}

void UI::Update(const Context& ctx, const Status& status) {
  weasel_probe::Scope probe(
      "ui.update",
      weasel_probe::Format(
          ",\"composing\":%d,\"candidate_count\":%zu,\"preedit_len\":%zu,"
          "\"aux_len\":%zu",
          status.composing, ctx.cinfo.candies.size(), ctx.preedit.str.size(),
          ctx.aux.str.size()));
  if (ctx_ == ctx && status_ == status)
    return;
  ctx_ = ctx;
  status_ = status;
  if (style_.candidate_abbreviate_length > 0) {
    for (auto& c : ctx_.cinfo.candies) {
      if (c.str.length() > (size_t)style_.candidate_abbreviate_length) {
        c.str =
            c.str.substr(0, (size_t)style_.candidate_abbreviate_length - 1) +
            L"..." + c.str.substr(c.str.length() - 1);
      }
    }
  }
  Refresh();
}
