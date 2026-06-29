#include "stdafx.h"
#include <string>
#include <algorithm>
#include <map>
#include <WeaselUI.h>
#include <WeaselProbe.h>

using namespace weasel;
#define STYLEORWEIGHT (L":[^:]*[^a-f0-9:]+[^:]*")

vector<wstring> ws_split(const wstring& in, const wstring& delim) {
  weasel_probe::Scope probe(
      "dwr.ws_split",
      weasel_probe::Format(",\"input_len\":%zu,\"delim_len\":%zu", in.size(),
                           delim.size()));
  std::wregex re{delim};
  auto result = vector<wstring>{
      std::wsregex_token_iterator(in.begin(), in.end(), re, -1),
      std::wsregex_token_iterator()};
  probe.Add(weasel_probe::Format(",\"count\":%zu", result.size()));
  return result;
}

DirectWriteResources::DirectWriteResources(weasel::UIStyle& style,
                                           UINT dpi = 96)
    : _style(style),
      dpiScaleFontPoint(0),
      dpiScaleLayout(0),
      pD2d1Factory(NULL),
      pDWFactory(NULL),
      pRenderTarget(NULL),
      pBrush(NULL),
      pTextLayout(NULL),
      pPreeditTextFormat(NULL),
      pTextFormat(NULL),
      pLabelTextFormat(NULL),
      pCommentTextFormat(NULL) {
  weasel_probe::Scope probe(
      "dwr.constructor",
      weasel_probe::Format(",\"dpi\":%u,\"font_face_len\":%zu,"
                           "\"label_font_face_len\":%zu,"
                           "\"comment_font_face_len\":%zu",
                           dpi, style.font_face.size(),
                           style.label_font_face.size(),
                           style.comment_font_face.size()));
  D2D1_TEXT_ANTIALIAS_MODE mode =
      _style.antialias_mode <= 3
          ? (D2D1_TEXT_ANTIALIAS_MODE)(_style.antialias_mode)
          : D2D1_TEXT_ANTIALIAS_MODE_FORCE_DWORD;  // prepare d2d1 resources
                                                   // create factory
  {
    weasel_probe::Scope factory_probe("dwr.create_d2d_factory");
    HRESULT hr = ::D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED,
                                     pD2d1Factory.ReleaseAndGetAddressOf());
    factory_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_factory\":%d",
                                           hr, pD2d1Factory != NULL));
    HR(hr);
  }
  // create IDWriteFactory
  {
    weasel_probe::Scope factory_probe("dwr.create_dwrite_factory");
    HRESULT hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(pDWFactory.ReleaseAndGetAddressOf()));
    factory_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_factory\":%d",
                                           hr, pDWFactory != NULL));
    HR(hr);
  }
  /* ID2D1HwndRenderTarget */
  const D2D1_PIXEL_FORMAT format = D2D1::PixelFormat(
      DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
  const D2D1_RENDER_TARGET_PROPERTIES properties =
      D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, format);
  {
    weasel_probe::Scope target_probe("dwr.create_dc_render_target");
    HRESULT hr = pD2d1Factory->CreateDCRenderTarget(&properties, &pRenderTarget);
    target_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_target\":%d", hr,
                                          pRenderTarget != NULL));
    HR(hr);
  }
  pRenderTarget->SetTextAntialiasMode(mode);
  pRenderTarget->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  {
    weasel_probe::Scope brush_probe("dwr.create_solid_brush");
    HRESULT hr = pRenderTarget->CreateSolidColorBrush(
        D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), pBrush.ReleaseAndGetAddressOf());
    brush_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_brush\":%d", hr,
                                         pBrush != NULL));
    HR(hr);
  }
  // get the dpi information
  dpiScaleFontPoint = dpiScaleLayout = (float)dpi;
  dpiScaleFontPoint /= 72.0f;
  dpiScaleLayout /= 96.0f;

  {
    weasel_probe::Scope init_probe("dwr.constructor.init_resources");
    HRESULT hr = InitResources(style, dpi);
    init_probe.Add(weasel_probe::Format(",\"hr\":%ld", hr));
  }
  probe.Add(weasel_probe::Format(",\"has_d2d\":%d,\"has_dwrite\":%d,"
                                 "\"has_target\":%d,\"has_brush\":%d",
                                 pD2d1Factory != NULL, pDWFactory != NULL,
                                 pRenderTarget != NULL, pBrush != NULL));
}

DirectWriteResources::~DirectWriteResources() {}

HRESULT DirectWriteResources::InitResources(const wstring& label_font_face,
                                            const int& label_font_point,
                                            const wstring& font_face,
                                            const int& font_point,
                                            const wstring& comment_font_face,
                                            const int& comment_font_point,
                                            const bool& vertical_text) {
  weasel_probe::Scope probe(
      "dwr.init_resources",
      weasel_probe::Format(",\"font_face_len\":%zu,\"label_font_face_len\":%zu,"
                           "\"comment_font_face_len\":%zu,\"font_point\":%d,"
                           "\"label_font_point\":%d,\"comment_font_point\":%d,"
                           "\"vertical_text\":%d",
                           font_face.size(), label_font_face.size(),
                           comment_font_face.size(), font_point,
                           label_font_point, comment_font_point,
                           vertical_text));
  // prepare d2d1 resources
  DWRITE_WORD_WRAPPING wrapping =
      ((_style.max_width == 0 &&
        _style.layout_type != UIStyle::LAYOUT_VERTICAL_TEXT) ||
       (_style.max_height == 0 &&
        _style.layout_type == UIStyle::LAYOUT_VERTICAL_TEXT))
          ? DWRITE_WORD_WRAPPING_NO_WRAP
          : DWRITE_WORD_WRAPPING_WHOLE_WORD;
  DWRITE_WORD_WRAPPING wrapping_preedit =
      ((_style.max_width == 0 &&
        _style.layout_type != UIStyle::LAYOUT_VERTICAL_TEXT) ||
       (_style.max_height == 0 &&
        _style.layout_type == UIStyle::LAYOUT_VERTICAL_TEXT))
          ? DWRITE_WORD_WRAPPING_NO_WRAP
          : DWRITE_WORD_WRAPPING_CHARACTER;
  DWRITE_FLOW_DIRECTION flow = _style.vertical_text_left_to_right
                                   ? DWRITE_FLOW_DIRECTION_LEFT_TO_RIGHT
                                   : DWRITE_FLOW_DIRECTION_RIGHT_TO_LEFT;

  // set main font a invalid font name, to make every font range customizable
  const wstring _mainFontFace = L"_InvalidFontName_";
  DWRITE_FONT_WEIGHT fontWeight = DWRITE_FONT_WEIGHT_NORMAL;
  DWRITE_FONT_STYLE fontStyle = DWRITE_FONT_STYLE_NORMAL;
  // convert percentage to float
  float linespacing = dpiScaleFontPoint * ((float)_style.linespacing / 100.0f);
  float baseline = dpiScaleFontPoint * ((float)_style.baseline / 100.0f);
  if (_style.layout_type == UIStyle::LAYOUT_VERTICAL_TEXT)
    baseline = linespacing / 2;

  auto init_font = [&](const char* role, const wstring& fontface, int fontpoint,
                       ComPtr<IDWriteTextFormat1>& _pTextFormat,
                       DWRITE_WORD_WRAPPING wrap) {
    weasel_probe::Scope font_probe(
        "dwr.init_font",
        weasel_probe::Format(",\"role\":\"%s\",\"font_face_len\":%zu,"
                             "\"font_point\":%d,\"wrap\":%d",
                             role, fontface.size(), fontpoint, wrap));
    vector<wstring> fontFaceStrVector;
    // text font text format set up
    {
      weasel_probe::Scope split_probe(
          "dwr.init_font.split",
          weasel_probe::Format(",\"role\":\"%s\"", role));
      fontFaceStrVector = ws_split(fontface, L",");
      split_probe.Add(
          weasel_probe::Format(",\"count\":%zu", fontFaceStrVector.size()));
    }
    // setup weight and style by the first unit of fontface setting string
    {
      weasel_probe::Scope parse_probe(
          "dwr.init_font.parse_font_face",
          weasel_probe::Format(",\"role\":\"%s\"", role));
      _ParseFontFace(fontface, fontWeight, fontStyle);
      parse_probe.Add(weasel_probe::Format(",\"weight\":%d,\"style\":%d",
                                           fontWeight, fontStyle));
    }
    if (!fontFaceStrVector.empty()) {
      weasel_probe::Scope regex_probe(
          "dwr.init_font.regex_replace_style",
          weasel_probe::Format(",\"role\":\"%s\",\"before_len\":%zu", role,
                               fontFaceStrVector[0].size()));
      fontFaceStrVector[0] = std::regex_replace(
          fontFaceStrVector[0], std::wregex(STYLEORWEIGHT, std::wregex::icase),
          L"");
      regex_probe.Add(
          weasel_probe::Format(",\"after_len\":%zu", fontFaceStrVector[0].size()));
    }
    // create text format with invalid font point will 'FAILED', no HR
    {
      weasel_probe::Scope format_probe(
          "dwr.init_font.create_text_format",
          weasel_probe::Format(",\"role\":\"%s\",\"font_size\":%.3f", role,
                               fontpoint * dpiScaleFontPoint));
      HRESULT hr = pDWFactory->CreateTextFormat(
          _mainFontFace.c_str(), NULL, fontWeight, fontStyle,
          DWRITE_FONT_STRETCH_NORMAL, fontpoint * dpiScaleFontPoint, L"",
          reinterpret_cast<IDWriteTextFormat**>(
              _pTextFormat.ReleaseAndGetAddressOf()));
      format_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_format\":%d",
                                            hr, _pTextFormat != NULL));
    }
    if (_pTextFormat != NULL) {
      if (vertical_text) {
        {
          weasel_probe::Scope prop_probe(
              "dwr.init_font.set_vertical_props",
              weasel_probe::Format(",\"role\":\"%s\"", role));
          HRESULT flow_hr = _pTextFormat->SetFlowDirection(flow);
          HR(flow_hr);
          HRESULT reading_hr =
              _pTextFormat->SetReadingDirection(DWRITE_READING_DIRECTION_TOP_TO_BOTTOM);
          HR(reading_hr);
          HRESULT align_hr =
              _pTextFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
          HR(align_hr);
          prop_probe.Add(weasel_probe::Format(
              ",\"flow_hr\":%ld,\"reading_hr\":%ld,\"align_hr\":%ld", flow_hr,
              reading_hr, align_hr));
        }
      } else
        {
          weasel_probe::Scope align_probe(
              "dwr.init_font.set_text_alignment",
              weasel_probe::Format(",\"role\":\"%s\"", role));
          HRESULT hr = _pTextFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
          align_probe.Add(weasel_probe::Format(",\"hr\":%ld", hr));
          HR(hr);
        }

      {
        weasel_probe::Scope prop_probe(
            "dwr.init_font.set_paragraph_wordwrap",
            weasel_probe::Format(",\"role\":\"%s\"", role));
        HRESULT paragraph_hr =
            _pTextFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        HR(paragraph_hr);
        HRESULT wrap_hr = _pTextFormat->SetWordWrapping(wrapping);
        HR(wrap_hr);
        prop_probe.Add(weasel_probe::Format(
            ",\"paragraph_hr\":%ld,\"wrap_hr\":%ld", paragraph_hr, wrap_hr));
      }
      {
        weasel_probe::Scope fallback_probe(
            "dwr.init_font.set_font_fallback",
            weasel_probe::Format(",\"role\":\"%s\",\"font_vector_count\":%zu",
                                 role, fontFaceStrVector.size()));
        _SetFontFallback(_pTextFormat, fontFaceStrVector);
      }
      if (_style.linespacing && _style.baseline) {
        weasel_probe::Scope spacing_probe(
            "dwr.init_font.set_line_spacing",
            weasel_probe::Format(",\"role\":\"%s\"", role));
        HRESULT hr = _pTextFormat->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,
                                                  fontpoint * linespacing,
                                                  fontpoint * baseline);
        spacing_probe.Add(weasel_probe::Format(",\"hr\":%ld", hr));
      }
    }
    font_probe.Add(weasel_probe::Format(",\"has_format\":%d,\"fallbacks\":%zu",
                                        _pTextFormat != NULL,
                                        fontFaceStrVector.size()));
    decltype(fontFaceStrVector)().swap(fontFaceStrVector);
  };
  init_font("text", font_face, font_point, pTextFormat, wrapping);
  init_font("preedit", font_face, font_point, pPreeditTextFormat,
            wrapping_preedit);
  init_font("label", label_font_face, label_font_point, pLabelTextFormat,
            wrapping);
  init_font("comment", comment_font_face, comment_font_point, pCommentTextFormat,
            wrapping);
  probe.Add(weasel_probe::Format(",\"has_text\":%d,\"has_preedit\":%d,"
                                 "\"has_label\":%d,\"has_comment\":%d",
                                 pTextFormat != NULL,
                                 pPreeditTextFormat != NULL,
                                 pLabelTextFormat != NULL,
                                 pCommentTextFormat != NULL));
  return S_OK;
}

HRESULT DirectWriteResources::InitResources(const UIStyle& style,
                                            const UINT& dpi = 96) {
  weasel_probe::Scope probe(
      "dwr.init_resources_style",
      weasel_probe::Format(",\"dpi\":%u,\"font_face_len\":%zu,"
                           "\"label_font_face_len\":%zu,"
                           "\"comment_font_face_len\":%zu",
                           dpi, style.font_face.size(),
                           style.label_font_face.size(),
                           style.comment_font_face.size()));
  _style = style;
  if (dpi) {
    dpiScaleFontPoint = dpi / 72.0f;
    dpiScaleLayout = dpi / 96.0f;
  }
  HRESULT hr = InitResources(style.label_font_face, style.label_font_point,
                             style.font_face, style.font_point,
                             style.comment_font_face, style.comment_font_point,
                             style.layout_type == UIStyle::LAYOUT_VERTICAL_TEXT);
  probe.Add(weasel_probe::Format(",\"hr\":%ld", hr));
  return hr;
}

void weasel::DirectWriteResources::SetDpi(const UINT& dpi) {
  weasel_probe::Scope probe("dwr.set_dpi",
                            weasel_probe::Format(",\"dpi\":%u", dpi));
  dpiScaleFontPoint = dpi / 72.0f;
  dpiScaleLayout = dpi / 96.0f;

  InitResources(_style);
}

static wstring _MatchWordsOutLowerCaseTrim1st(const wstring& wstr,
                                               const wstring& pat) {
  weasel_probe::Scope probe(
      "dwr.match_words",
      weasel_probe::Format(",\"input_len\":%zu,\"pattern_len\":%zu",
                           wstr.size(), pat.size()));
  wstring mat = L"";
  std::wsmatch mc;
  std::wregex pattern(pat, std::wregex::icase);
  wstring::const_iterator iter = wstr.cbegin();
  wstring::const_iterator end = wstr.cend();
  while (regex_search(iter, end, mc, pattern)) {
    for (const auto& m : mc) {
      mat = m;
      mat = mat.substr(1);
      break;
    }
    iter = mc.suffix().first;
  }
  wstring res;
  std::transform(mat.begin(), mat.end(), std::back_inserter(res), ::tolower);
  probe.Add(weasel_probe::Format(",\"match_len\":%zu", res.size()));
  return res;
}

void DirectWriteResources::_ParseFontFace(const wstring& fontFaceStr,
                                          DWRITE_FONT_WEIGHT& fontWeight,
                                          DWRITE_FONT_STYLE& fontStyle) {
  weasel_probe::Scope probe(
      "dwr.parse_font_face",
      weasel_probe::Format(",\"font_face_len\":%zu", fontFaceStr.size()));
  const wstring patWeight(
      L"(:thin|:extra_light|:ultra_light|:light|:semi_light|:medium|:demi_bold|"
      L":semi_bold|:bold|:extra_bold|:ultra_bold|:black|:heavy|:extra_black|:"
      L"ultra_black)");
  const std::map<wstring, DWRITE_FONT_WEIGHT> _mapWeight = {
      {L"thin", DWRITE_FONT_WEIGHT_THIN},
      {L"extra_light", DWRITE_FONT_WEIGHT_EXTRA_LIGHT},
      {L"ultra_light", DWRITE_FONT_WEIGHT_ULTRA_LIGHT},
      {L"light", DWRITE_FONT_WEIGHT_LIGHT},
      {L"semi_light", DWRITE_FONT_WEIGHT_SEMI_LIGHT},
      {L"medium", DWRITE_FONT_WEIGHT_MEDIUM},
      {L"demi_bold", DWRITE_FONT_WEIGHT_DEMI_BOLD},
      {L"semi_bold", DWRITE_FONT_WEIGHT_SEMI_BOLD},
      {L"bold", DWRITE_FONT_WEIGHT_BOLD},
      {L"extra_bold", DWRITE_FONT_WEIGHT_EXTRA_BOLD},
      {L"ultra_bold", DWRITE_FONT_WEIGHT_ULTRA_BOLD},
      {L"black", DWRITE_FONT_WEIGHT_BLACK},
      {L"heavy", DWRITE_FONT_WEIGHT_HEAVY},
      {L"extra_black", DWRITE_FONT_WEIGHT_EXTRA_BLACK},
      {L"normal", DWRITE_FONT_WEIGHT_NORMAL},
      {L"ultra_black", DWRITE_FONT_WEIGHT_ULTRA_BLACK}};
  wstring weight = _MatchWordsOutLowerCaseTrim1st(fontFaceStr, patWeight);
  auto it = _mapWeight.find(weight);
  fontWeight =
      (it != _mapWeight.end()) ? it->second : DWRITE_FONT_WEIGHT_NORMAL;

  const wstring patStyle(L"(:italic|:oblique|:normal)");
  const std::map<wstring, DWRITE_FONT_STYLE> _mapStyle = {
      {L"italic", DWRITE_FONT_STYLE_ITALIC},
      {L"oblique", DWRITE_FONT_STYLE_OBLIQUE},
      {L"normal", DWRITE_FONT_STYLE_NORMAL},
  };
  wstring style = _MatchWordsOutLowerCaseTrim1st(fontFaceStr, patStyle);
  auto it2 = _mapStyle.find(style);
  fontStyle = (it2 != _mapStyle.end()) ? it2->second : DWRITE_FONT_STYLE_NORMAL;
  probe.Add(weasel_probe::Format(",\"weight\":%d,\"style\":%d",
                                 fontWeight, fontStyle));
}

static UINT GetValue(const wstring& wstr, const int fallback) {
  try {
    return std::stoul(wstr.c_str(), 0, 16);
  } catch (...) {
    return fallback;
  }
}

void DirectWriteResources::_SetFontFallback(
    ComPtr<IDWriteTextFormat1>& textFormat,
    const vector<wstring>& fontVector) {
  weasel_probe::Scope probe(
      "dwr.set_font_fallback",
      weasel_probe::Format(",\"font_vector_count\":%zu", fontVector.size()));
  ComPtr<IDWriteFontFallback> pSysFallback;
  {
    weasel_probe::Scope sys_probe("dwr.fallback.get_system");
    HRESULT hr =
        pDWFactory->GetSystemFontFallback(pSysFallback.ReleaseAndGetAddressOf());
    sys_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_fallback\":%d", hr,
                                       pSysFallback != NULL));
    HR(hr);
  }
  ComPtr<IDWriteFontFallback> pFontFallback = NULL;
  ComPtr<IDWriteFontFallbackBuilder> pFontFallbackBuilder = NULL;
  {
    weasel_probe::Scope builder_probe("dwr.fallback.create_builder");
    HRESULT hr = pDWFactory->CreateFontFallbackBuilder(
        pFontFallbackBuilder.ReleaseAndGetAddressOf());
    builder_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_builder\":%d",
                                           hr, pFontFallbackBuilder != NULL));
    HR(hr);
  }
  vector<wstring> fallbackFontsVector;
  for (UINT32 i = 0; i < fontVector.size(); i++) {
    weasel_probe::Scope item_probe(
        "dwr.fallback.add_mapping_item",
        weasel_probe::Format(",\"index\":%u,\"font_len\":%zu", i,
                             fontVector[i].size()));
    {
      weasel_probe::Scope split_probe(
          "dwr.fallback.add_mapping_item.split",
          weasel_probe::Format(",\"index\":%u", i));
      fallbackFontsVector = ws_split(fontVector[i], L":");
      split_probe.Add(
          weasel_probe::Format(",\"count\":%zu", fallbackFontsVector.size()));
    }
    wstring _fontFaceWstr, firstWstr, lastWstr;
    if (fallbackFontsVector.size() == 3) {
      _fontFaceWstr = fallbackFontsVector[0];
      firstWstr = fallbackFontsVector[1];
      lastWstr = fallbackFontsVector[2];
      if (lastWstr.empty())
        lastWstr = L"10ffff";
      if (firstWstr.empty())
        firstWstr = L"0";
    } else if (fallbackFontsVector.size() == 2)  // fontName : codepoint
    {
      _fontFaceWstr = fallbackFontsVector[0];
      firstWstr = fallbackFontsVector[1];
      if (firstWstr.empty())
        firstWstr = L"0";
      lastWstr = L"10ffff";
    } else if (fallbackFontsVector.size() ==
               1)  // if only font defined, use all range
    {
      _fontFaceWstr = fallbackFontsVector[0];
      firstWstr = L"0";
      lastWstr = L"10ffff";
    }
    UINT first = GetValue(firstWstr, 0), last = GetValue(lastWstr, 0x10ffff);
    DWRITE_UNICODE_RANGE range = {first, last};
    const WCHAR* familys = {_fontFaceWstr.c_str()};
    HRESULT hr = pFontFallbackBuilder->AddMapping(&range, 1, &familys, 1);
    item_probe.Add(weasel_probe::Format(
        ",\"hr\":%ld,\"first\":%u,\"last\":%u,\"family_len\":%zu,"
        "\"parts\":%zu",
        hr, first, last, _fontFaceWstr.size(), fallbackFontsVector.size()));
    HR(hr);
    decltype(fallbackFontsVector)().swap(fallbackFontsVector);
  }
  // add system defalt font fallback
  {
    weasel_probe::Scope add_sys_probe("dwr.fallback.add_system_mappings");
    HRESULT hr = pFontFallbackBuilder->AddMappings(pSysFallback.Get());
    add_sys_probe.Add(weasel_probe::Format(",\"hr\":%ld", hr));
    HR(hr);
  }
  {
    weasel_probe::Scope create_probe("dwr.fallback.create_font_fallback");
    HRESULT hr = pFontFallbackBuilder->CreateFontFallback(
        pFontFallback.ReleaseAndGetAddressOf());
    create_probe.Add(weasel_probe::Format(",\"hr\":%ld,\"has_fallback\":%d",
                                          hr, pFontFallback != NULL));
    HR(hr);
  }
  {
    weasel_probe::Scope set_probe("dwr.fallback.set_on_text_format");
    HRESULT hr = textFormat->SetFontFallback(pFontFallback.Get());
    set_probe.Add(weasel_probe::Format(",\"hr\":%ld", hr));
    HR(hr);
  }
  probe.Add(weasel_probe::Format(",\"has_system\":%d,\"has_custom\":%d",
                                 pSysFallback != NULL, pFontFallback != NULL));
  decltype(fallbackFontsVector)().swap(fallbackFontsVector);
}
