#include "stdafx.h"
#include "WeaselTSF.h"
#include "CandidateList.h"
#include "ResponseParser.h"
#include <WeaselProbe.h>

STDAPI WeaselTSF::DoEditSession(TfEditCookie ec) {
  weasel_probe::Scope probe("tsf.do_edit_session");
  // get commit string from server
  std::wstring commit;
  weasel::Config config;
  auto context = std::make_shared<weasel::Context>();
  weasel::ResponseParser parser(&commit, context.get(), &_status, &config,
                                &_cand->style());

  bool ok = false;
  {
    weasel_probe::Scope response_probe("tsf.get_response_data");
    ok = m_client.GetResponseData(std::ref(parser));
    response_probe.Add(weasel_probe::Format(",\"ok\":%d", ok));
  }

  _UpdateLanguageBar(_status);

  if (ok) {
    if (!commit.empty()) {
      probe.Add(weasel_probe::Format(",\"commit_len\":%zu", commit.length()));
      // For auto-selecting, commit and preedit can both exist.
      // Commit and close the original composition first.
      if (!_IsComposing()) {
        _StartComposition(_pEditSessionContext,
                          _fCUASWorkaroundEnabled && !config.inline_preedit);
      }
      _InsertText(_pEditSessionContext, commit);
      _EndComposition(_pEditSessionContext, false);
      _committed = TRUE;
    } else {
      _committed = FALSE;
    }
    if (_status.composing && !_IsComposing()) {
      _StartComposition(_pEditSessionContext,
                        _fCUASWorkaroundEnabled && !config.inline_preedit);
    } else if (!_status.composing && _IsComposing()) {
      _EndComposition(_pEditSessionContext, true);
    }
    if (_IsComposing() && config.inline_preedit) {
      _ShowInlinePreedit(_pEditSessionContext, context);
    }
    _UpdateCompositionWindow(_pEditSessionContext);
  }

  _UpdateUI(*context, _status);

  probe.Add(weasel_probe::Format(
      ",\"ok\":%d,\"composing\":%d,\"candidate_count\":%zu,\"preedit_len\":%zu",
      ok, _status.composing, context->cinfo.candies.size(),
      context->preedit.str.size()));
  return TRUE;
}
