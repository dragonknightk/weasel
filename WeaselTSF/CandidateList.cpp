#include "stdafx.h"

#include "WeaselTSF.h"
#include "CandidateList.h"
#include <KeyEvent.h>
#include <WeaselProbe.h>
#include <math.h>

using namespace std;
using namespace weasel;

CCandidateList::CCandidateList(com_ptr<WeaselTSF> pTextService)
    : _ui(make_unique<UI>()), _tsf(pTextService), _pbShow(TRUE) {
  _cRef = 1;
}

CCandidateList::~CCandidateList() {}

STDMETHODIMP CCandidateList::QueryInterface(REFIID riid, void** ppvObj) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.query_interface",
      weasel_probe::Format(",\"riid_data1\":%lu", riid.Data1));
  if (ppvObj == nullptr) {
    probe.Add(",\"hr\":-2147024809");
    return E_INVALIDARG;
  }

  *ppvObj = nullptr;

  if (IsEqualIID(riid, IID_ITfUIElement) ||
      IsEqualIID(riid, IID_ITfCandidateListUIElement) ||
      IsEqualIID(riid, IID_ITfCandidateListUIElementBehavior)) {
    *ppvObj = (ITfCandidateListUIElementBehavior*)this;
  } else if (IsEqualIID(riid, IID_IUnknown) ||
             IsEqualIID(riid,
                        __uuidof(ITfIntegratableCandidateListUIElement))) {
    *ppvObj = (ITfIntegratableCandidateListUIElement*)this;
  }

  if (*ppvObj) {
    AddRef();
    probe.Add(",\"hr\":0,\"matched\":1");
    return S_OK;
  }

  probe.Add(",\"hr\":-2147467262,\"matched\":0");
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) CCandidateList::AddRef(void) {
  return ++_cRef;
}

STDMETHODIMP_(ULONG) CCandidateList::Release(void) {
  LONG cr = --_cRef;

  assert(_cRef >= 0);

  if (_cRef == 0) {
    delete this;
  }

  return cr;
}

STDMETHODIMP CCandidateList::GetDescription(BSTR* pbstr) {
  weasel_probe::Scope probe("tsf.candidate_list.get_description");
  static auto str = SysAllocString(L"Candidate List");
  if (pbstr) {
    *pbstr = str;
  }
  return S_OK;
}

STDMETHODIMP CCandidateList::GetGUID(GUID* pguid) {
  weasel_probe::Scope probe("tsf.candidate_list.get_guid");
  /// 36c3c795-7159-45aa-ab12-30229a51dbd3
  *pguid = {0x36c3c795,
            0x7159,
            0x45aa,
            {0xab, 0x12, 0x30, 0x22, 0x9a, 0x51, 0xdb, 0xd3}};
  return S_OK;
}

STDMETHODIMP CCandidateList::Show(BOOL showCandidateWindow) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.show",
      weasel_probe::Format(",\"show\":%d", showCandidateWindow));
  if (showCandidateWindow)
    _ui->Show();
  else
    _ui->Hide();
  return S_OK;
}

STDMETHODIMP CCandidateList::IsShown(BOOL* pIsShow) {
  weasel_probe::Scope probe("tsf.candidate_list.is_shown");
  *pIsShow = _ui->IsShown();
  probe.Add(weasel_probe::Format(",\"shown\":%d", *pIsShow));
  return S_OK;
}

STDMETHODIMP CCandidateList::GetUpdatedFlags(DWORD* pdwFlags) {
  weasel_probe::Scope probe("tsf.candidate_list.get_updated_flags");
  if (!pdwFlags)
    return E_INVALIDARG;

  *pdwFlags = TF_CLUIE_DOCUMENTMGR | TF_CLUIE_COUNT | TF_CLUIE_SELECTION |
              TF_CLUIE_STRING | TF_CLUIE_CURRENTPAGE;
  probe.Add(weasel_probe::Format(",\"flags\":%lu", *pdwFlags));
  return S_OK;
}

STDMETHODIMP CCandidateList::GetDocumentMgr(ITfDocumentMgr** ppdim) {
  weasel_probe::Scope probe("tsf.candidate_list.get_document_mgr");
  *ppdim = nullptr;
  auto pThreadMgr = _tsf->_GetThreadMgr();
  if (pThreadMgr == nullptr) {
    probe.Add(",\"hr\":-2147467259,\"reason\":\"no_thread_mgr\"");
    return E_FAIL;
  }
  HRESULT hr;
  {
    weasel_probe::Scope focus_probe("tsf.candidate_list.get_document_mgr.focus");
    hr = pThreadMgr->GetFocus(ppdim);
    focus_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_doc\":%d", hr,
                                         *ppdim != nullptr));
  }
  if (FAILED(hr) || (*ppdim == nullptr)) {
    probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_doc\":%d", hr,
                                   *ppdim != nullptr));
    return E_FAIL;
  }
  probe.Add(",\"hr\":0,\"has_doc\":1");
  return S_OK;
}

STDMETHODIMP CCandidateList::GetCount(UINT* pCandidateCount) {
  weasel_probe::Scope probe("tsf.candidate_list.get_count");
  *pCandidateCount = static_cast<UINT>(_ui->ctx().cinfo.candies.size());
  probe.Add(weasel_probe::Format(",\"count\":%u", *pCandidateCount));
  return S_OK;
}

STDMETHODIMP CCandidateList::GetSelection(UINT* pSelectedCandidateIndex) {
  weasel_probe::Scope probe("tsf.candidate_list.get_selection");
  *pSelectedCandidateIndex = _ui->ctx().cinfo.highlighted;
  probe.Add(weasel_probe::Format(",\"selection\":%u",
                                 *pSelectedCandidateIndex));
  return S_OK;
}

STDMETHODIMP CCandidateList::GetString(UINT uIndex, BSTR* pbstr) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.get_string",
      weasel_probe::Format(",\"index\":%u", uIndex));
  *pbstr = nullptr;
  auto& cinfo = _ui->ctx().cinfo;
  if (uIndex >= cinfo.candies.size()) {
    probe.Add(weasel_probe::Format(",\"hr\":-2147024809,\"count\":%zu",
                                   cinfo.candies.size()));
    return E_INVALIDARG;
  }

  auto& str = cinfo.candies[uIndex].str;
  *pbstr = SysAllocStringLen(str.c_str(), static_cast<UINT>(str.size()) + 1);

  probe.Add(weasel_probe::Format(",\"hr\":0,\"len\":%zu", str.size()));
  return S_OK;
}

STDMETHODIMP CCandidateList::GetPageIndex(UINT* pIndex,
                                          UINT uSize,
                                          UINT* puPageCnt) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.get_page_index",
      weasel_probe::Format(",\"size\":%u,\"has_index\":%d,\"has_page_cnt\":%d",
                           uSize, pIndex != nullptr, puPageCnt != nullptr));
  if (!puPageCnt) {
    probe.Add(",\"hr\":-2147024809");
    return E_INVALIDARG;
  }
  *puPageCnt = 1;
  if (pIndex) {
    if (uSize < *puPageCnt) {
      probe.Add(weasel_probe::Format(",\"hr\":-2147024809,\"page_cnt\":%u",
                                     *puPageCnt));
      return E_INVALIDARG;
    }
    *pIndex = 0;
  }
  probe.Add(weasel_probe::Format(",\"hr\":0,\"page_cnt\":%u", *puPageCnt));
  return S_OK;
}

STDMETHODIMP CCandidateList::SetPageIndex(UINT* pIndex, UINT uPageCnt) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.set_page_index",
      weasel_probe::Format(",\"page_cnt\":%u,\"has_index\":%d", uPageCnt,
                           pIndex != nullptr));
  if (!pIndex)
    return E_INVALIDARG;
  return S_OK;
}

STDMETHODIMP CCandidateList::GetCurrentPage(UINT* puPage) {
  weasel_probe::Scope probe("tsf.candidate_list.get_current_page");
  *puPage = 0;
  return S_OK;
}

STDMETHODIMP CCandidateList::SetSelection(UINT nIndex) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.set_selection",
      weasel_probe::Format(",\"index\":%u", nIndex));
  _ui->ctx().cinfo.highlighted = nIndex;
  return S_OK;
}

STDMETHODIMP CCandidateList::Finalize(void) {
  weasel_probe::Scope probe("tsf.candidate_list.finalize");
  Destroy();
  return S_OK;
}

STDMETHODIMP CCandidateList::Abort(void) {
  weasel_probe::Scope probe("tsf.candidate_list.abort");
  _tsf->_AbortComposition(true);
  Destroy();
  return S_OK;
}

STDMETHODIMP CCandidateList::SetIntegrationStyle(GUID guidIntegrationStyle) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.set_integration_style",
      weasel_probe::Format(",\"guid_data1\":%lu", guidIntegrationStyle.Data1));
  return S_OK;
}

STDMETHODIMP CCandidateList::GetSelectionStyle(
    TfIntegratableCandidateListSelectionStyle* ptfSelectionStyle) {
  weasel_probe::Scope probe("tsf.candidate_list.get_selection_style");
  *ptfSelectionStyle = _selectionStyle;
  probe.Add(weasel_probe::Format(",\"style\":%d", *ptfSelectionStyle));
  return S_OK;
}

STDMETHODIMP CCandidateList::OnKeyDown(WPARAM wParam,
                                       LPARAM lParam,
                                       BOOL* pIsEaten) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.on_key_down",
      weasel_probe::Format(",\"wparam\":%llu,\"lparam\":%lld",
                           static_cast<unsigned long long>(wParam),
                           static_cast<long long>(lParam)));
  *pIsEaten = TRUE;
  return S_OK;
}

STDMETHODIMP CCandidateList::ShowCandidateNumbers(BOOL* pIsShow) {
  weasel_probe::Scope probe("tsf.candidate_list.show_candidate_numbers");
  *pIsShow = TRUE;
  return S_OK;
}

STDMETHODIMP CCandidateList::FinalizeExactCompositionString() {
  weasel_probe::Scope probe(
      "tsf.candidate_list.finalize_exact_composition_string");
  _tsf->_AbortComposition(false);
  return E_NOTIMPL;
}

void CCandidateList::UpdateUI(const Context& ctx, const Status& status) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.update_ui",
      weasel_probe::Format(
          ",\"composing\":%d,\"candidate_count\":%zu,\"preedit_len\":%zu,"
          "\"aux_len\":%zu",
          status.composing, ctx.cinfo.candies.size(), ctx.preedit.str.size(),
          ctx.aux.str.size()));
  if (_ui->style().inline_preedit) {
    _ui->style().client_caps |= weasel::INLINE_PREEDIT_CAPABLE;
  } else {
    _ui->style().client_caps &= ~weasel::INLINE_PREEDIT_CAPABLE;
  }

  /// In UWP, candidate window will only be shown
  /// if it is owned by active view window
  //_UpdateOwner();
  _ui->Update(ctx, status);
  _UpdateUIElement();

  if (status.composing)
    Show(_pbShow);
  else
    Show(FALSE);
}

void CCandidateList::UpdateStyle(const UIStyle& sty) {
  _style = sty;
  _ui->style() = sty;
}

void CCandidateList::UpdateInputPosition(RECT const& rc) {
  weasel_probe::Scope probe(
      "tsf.candidate_list.update_input_position",
      weasel_probe::Format(
          ",\"left\":%ld,\"top\":%ld,\"right\":%ld,\"bottom\":%ld", rc.left,
          rc.top, rc.right, rc.bottom));
  _ui->UpdateInputPosition(rc);
}

void CCandidateList::Destroy() {
  // EndUI();
  Show(FALSE);
  _DisposeUIWindow();
}

void CCandidateList::DestroyAll() {
  // EndUI();
  Show(FALSE);
  _DisposeUIWindowAll();
}

void CCandidateList::PrewarmUIResources() {
  weasel_probe::Scope probe("tsf.candidate_list.prewarm_ui_resources");
  if (_ui == nullptr) {
    probe.Add(",\"ok\":0,\"reason\":\"null_ui\"");
    return;
  }
  if (_style.font_point <= 0) {
    probe.Add(weasel_probe::Format(
        ",\"ok\":0,\"reason\":\"style_not_ready\",\"font_point\":%d",
        _style.font_point));
    return;
  }
  _ui->style() = _style;
  bool ok = _ui->Prewarm();
  probe.Add(weasel_probe::Format(",\"ok\":%d", ok));
}

UIStyle& CCandidateList::style() {
  // return _ui->style();
  return _style;
}

HWND CCandidateList::_GetActiveWnd() {
  weasel_probe::Scope probe("tsf.candidate_list.get_active_wnd");
  com_ptr<ITfDocumentMgr> pDocumentMgr;
  com_ptr<ITfContext> pContext;
  com_ptr<ITfContextView> pContextView;
  com_ptr<ITfThreadMgr> pThreadMgr = _tsf->_GetThreadMgr();

  HWND w = NULL;
  HRESULT focus_hr = E_FAIL;
  HRESULT top_hr = E_FAIL;
  HRESULT view_hr = E_FAIL;
  HRESULT wnd_hr = E_FAIL;

  // Reset current context
  _pContextDocument = nullptr;

  if (pThreadMgr != nullptr) {
    {
      weasel_probe::Scope focus_probe("tsf.candidate_list.active_wnd.get_focus");
      focus_hr = pThreadMgr->GetFocus(&pDocumentMgr);
      focus_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_doc\":%d",
                                           focus_hr,
                                           pDocumentMgr != nullptr));
    }
    if (SUCCEEDED(focus_hr) && pDocumentMgr != nullptr) {
      {
        weasel_probe::Scope top_probe("tsf.candidate_list.active_wnd.get_top");
        top_hr = pDocumentMgr->GetTop(&pContext);
        top_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_context\":%d",
                                           top_hr, pContext != nullptr));
      }
    }
    if (SUCCEEDED(top_hr) && pContext != nullptr) {
      {
        weasel_probe::Scope view_probe(
            "tsf.candidate_list.active_wnd.get_active_view");
        view_hr = pContext->GetActiveView(&pContextView);
        view_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_view\":%d",
                                            view_hr, pContextView != nullptr));
      }
    }
    if (SUCCEEDED(view_hr) && pContextView != nullptr) {
      // Set current context
      _pContextDocument = pContext;
      {
        weasel_probe::Scope wnd_probe("tsf.candidate_list.active_wnd.get_wnd");
        wnd_hr = pContextView->GetWnd(&w);
        wnd_probe.Add(weasel_probe::Format(
            ",\"hr\":%ld,\"hwnd\":%llu", wnd_hr,
            static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(w))));
      }
    }
  }

  bool used_fallback = false;
  if (w == NULL) {
    weasel_probe::Scope fallback_probe(
        "tsf.candidate_list.active_wnd.get_focus_fallback");
    w = ::GetFocus();
    used_fallback = true;
    fallback_probe.Add(weasel_probe::Format(
        ",\"hwnd\":%llu",
        static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(w))));
  }
  probe.Add(weasel_probe::Format(
      ",\"focus_hr\":%ld,\"top_hr\":%ld,\"view_hr\":%ld,\"wnd_hr\":%ld,"
      "\"hwnd\":%llu,\"fallback\":%d,\"has_context_doc\":%d",
      focus_hr, top_hr, view_hr, wnd_hr,
      static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(w)),
      used_fallback, _pContextDocument != nullptr));
  return w;
}

HRESULT CCandidateList::_UpdateUIElement() {
  weasel_probe::Scope probe("tsf.candidate_list.update_ui_element");
  HRESULT hr = S_OK;

  com_ptr<ITfUIElementMgr> pUIElementMgr;
  com_ptr<ITfThreadMgr> pThreadMgr = _tsf->_GetThreadMgr();
  if (nullptr == pThreadMgr) {
    probe.Add(",\"reason\":\"no_thread_mgr\"");
    return S_OK;
  }
  {
    weasel_probe::Scope qi_probe("tsf.candidate_list.update_ui_element.qi");
    hr = pThreadMgr->QueryInterface(IID_ITfUIElementMgr, (void**)&pUIElementMgr);
    qi_probe.Add(
        weasel_probe::Format(",\"hr\":%ld,\"has_mgr\":%d", hr,
                             pUIElementMgr != nullptr));
  }

  if (hr == S_OK) {
    weasel_probe::Scope update_probe(
        "tsf.candidate_list.update_ui_element.call",
        weasel_probe::Format(",\"uiid\":%lu", uiid));
    HRESULT update_hr = pUIElementMgr->UpdateUIElement(uiid);
    update_probe.Add(weasel_probe::Format(",\"hr\":%ld", update_hr));
  }

  probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_mgr\":%d", hr,
                                 pUIElementMgr != nullptr));
  return S_OK;
}

void CCandidateList::StartUI() {
  weasel_probe::Scope probe("tsf.candidate_list.start_ui");
  com_ptr<ITfThreadMgr> pThreadMgr;
  {
    weasel_probe::Scope thread_mgr_probe(
        "tsf.candidate_list.start_ui.get_thread_mgr");
    pThreadMgr = _tsf->_GetThreadMgr();
    thread_mgr_probe.Add(
        weasel_probe::Format(",\"has_mgr\":%d", pThreadMgr != nullptr));
  }
  if (!pThreadMgr) {
    probe.Add(",\"reason\":\"no_thread_mgr\"");
    return;
  }

  com_ptr<ITfUIElementMgr> pUIElementMgr;
  HRESULT hr;
  {
    weasel_probe::Scope qi_probe("tsf.candidate_list.start_ui.qi");
    hr = pThreadMgr->QueryInterface(&pUIElementMgr);
    qi_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_mgr\":%d", hr,
                                      pUIElementMgr != nullptr));
  }
  if (FAILED(hr)) {
    probe.Add(weasel_probe::Format(",\"hr\":%ld,\"reason\":\"qi_failed\"",
                                   hr));
    return;
  }

  if (pUIElementMgr == NULL) {
    probe.Add(",\"reason\":\"null_ui_element_mgr\"");
    return;
  }

  if (!_ui->uiCallback()) {
    weasel_probe::Scope callback_probe(
        "tsf.candidate_list.start_ui.set_callback");
    _ui->SetUICallBack([this](size_t* const sel, size_t* const hov,
                              bool* const next, bool* const scroll_next) {
      _tsf->HandleUICallback(sel, hov, next, scroll_next);
    });
  }
  {
    weasel_probe::Scope begin_probe("tsf.candidate_list.begin_ui_element");
    hr = pUIElementMgr->BeginUIElement(this, &_pbShow, &uiid);
    begin_probe.Add(weasel_probe::Format(
        ",\"hr\":%ld,\"show\":%d,\"uiid\":%lu", hr, _pbShow, uiid));
  }
  // pUIElementMgr->UpdateUIElement(uiid);
  if (_pbShow) {
    weasel_probe::Scope style_probe("tsf.candidate_list.start_ui.copy_style");
    _ui->style() = _style;
    style_probe.Finish();
    _MakeUIWindow();
  }
  probe.Add(weasel_probe::Format(",\"hr\":%ld,\"show\":%d,\"uiid\":%lu", hr,
                                 _pbShow, uiid));
}

void CCandidateList::EndUI() {
  weasel_probe::Scope probe("tsf.candidate_list.end_ui");
  com_ptr<ITfThreadMgr> pThreadMgr = _tsf->_GetThreadMgr();
  if (pThreadMgr) {
    com_ptr<ITfUIElementMgr> emgr;
    auto hr = pThreadMgr->QueryInterface(&emgr);
    if (FAILED(hr))
      return;
    if (emgr != NULL)
      emgr->EndUIElement(uiid);
  }
  _DisposeUIWindow();
}

com_ptr<ITfContext> CCandidateList::GetContextDocument() {
  return _pContextDocument;
}

void CCandidateList::_DisposeUIWindow() {
  if (_ui == nullptr) {
    return;
  }

  _ui->Destroy();
}

void CCandidateList::_DisposeUIWindowAll() {
  if (_ui == nullptr) {
    return;
  }

  // call _ui->Destroy(true) to clean resources
  _ui->Destroy(true);
}

void CCandidateList::_MakeUIWindow() {
  weasel_probe::Scope probe("tsf.candidate_list.make_ui_window");
  HWND p = _GetActiveWnd();
  {
    weasel_probe::Scope create_probe(
        "tsf.candidate_list.create_ui_window",
        weasel_probe::Format(
            ",\"owner\":%llu",
            static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(p))));
    _ui->Create(p);
  }
  probe.Add(weasel_probe::Format(
      ",\"owner\":%llu",
      static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(p))));
}

void WeaselTSF::_UpdateUI(const Context& ctx, const Status& status) {
  weasel_probe::Scope probe(
      "tsf.update_ui",
      weasel_probe::Format(
          ",\"composing\":%d,\"candidate_count\":%zu,\"preedit_len\":%zu,"
          "\"aux_len\":%zu",
          status.composing, ctx.cinfo.candies.size(), ctx.preedit.str.size(),
          ctx.aux.str.size()));
  _cand->UpdateUI(ctx, status);
}

void WeaselTSF::_StartUI() {
  _cand->StartUI();
}

void WeaselTSF::_EndUI() {
  _cand->EndUI();
}

void WeaselTSF::_ShowUI() {
  _cand->Show(TRUE);
}

void WeaselTSF::_HideUI() {
  _cand->Show(FALSE);
}

com_ptr<ITfContext> WeaselTSF::_GetUIContextDocument() {
  return _cand->GetContextDocument();
}

void WeaselTSF::_DeleteCandidateList() {
  _cand->Destroy();
}

void WeaselTSF::_SelectCandidateOnCurrentPage(size_t index) {
  weasel_probe::Scope probe(
      "tsf.select_candidate_on_current_page",
      weasel_probe::Format(",\"index\":%zu", index));
  m_client.SelectCandidateOnCurrentPage(index);
  // simulate a VK_SELECT presskey to get data back and DoEditSession
  // the simulated keycode must be the one make TranslateKeycode Non-Zero return
  // fix me: are there any better ways?
  INPUT inputs[2];
  inputs[0].type = INPUT_KEYBOARD;
  inputs[0].ki = {VK_SELECT, 0, 0, 0, 0};
  inputs[1].type = INPUT_KEYBOARD;
  inputs[1].ki = {VK_SELECT, 0, KEYEVENTF_KEYUP, 0, 0};
  ::SendInput(sizeof(inputs) / sizeof(INPUT), inputs, sizeof(INPUT));
}

void WeaselTSF::_HandleMousePageEvent(bool* const nextPage,
                                      bool* const scrollNextPage) {
  weasel_probe::Scope probe(
      "tsf.handle_mouse_page_event",
      weasel_probe::Format(",\"next_page\":%d,\"scroll_next_page\":%d",
                           nextPage ? *nextPage : -1,
                           scrollNextPage ? *scrollNextPage : -1));
  // from scrolling event
  if (scrollNextPage) {
    if (_cand->style().paging_on_scroll)
      m_client.ChangePage(!(*scrollNextPage));
    else {
      UINT current_select = 0, cand_count = 0;
      _cand->GetSelection(&current_select);
      _cand->GetCount(&cand_count);
      bool is_reposition = _cand->GetIsReposition();
      int offset = *scrollNextPage ? 1 : -1;
      offset = offset * (is_reposition ? -1 : 1);
      int index = (int)current_select + offset;
      if (index >= 0 && index < (int)cand_count)
        m_client.HighlightCandidateOnCurrentPage((size_t)index);
      else {
        KeyEvent ke{0, 0};
        ke.keycode = (index < 0) ? ibus::Up : ibus::Down;
        m_client.ProcessKeyEvent(ke);
      }
    }
  } else {  // from click event
    m_client.ChangePage(!(*nextPage));
  }
  _UpdateComposition(_pEditSessionContext);
}

void WeaselTSF::_HandleMouseHoverEvent(const size_t index) {
  weasel_probe::Scope probe(
      "tsf.handle_mouse_hover_event",
      weasel_probe::Format(",\"index\":%zu", index));
  UINT current_select = 0;
  _cand->GetSelection(&current_select);

  if (index != current_select) {
    m_client.HighlightCandidateOnCurrentPage(index);
    _UpdateComposition(_pEditSessionContext);
  }
}

void WeaselTSF::HandleUICallback(size_t* const sel,
                                 size_t* const hov,
                                 bool* const next,
                                 bool* const scroll_next) {
  weasel_probe::Scope probe(
      "tsf.handle_ui_callback",
      weasel_probe::Format(",\"has_sel\":%d,\"has_hov\":%d,"
                           "\"has_next\":%d,\"has_scroll_next\":%d",
                           !!sel, !!hov, !!next, !!scroll_next));
  if (sel)
    _SelectCandidateOnCurrentPage(*sel);
  else if (hov)
    _HandleMouseHoverEvent(*hov);
  else if (next || scroll_next)
    _HandleMousePageEvent(next, scroll_next);
}
