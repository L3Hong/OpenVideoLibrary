#include "app.h"

namespace ovl {

void App::OnBeforeCommandLineProcessing(const CefString& process_type,
                                        CefRefPtr<CefCommandLine> command_line) {
  if (!process_type.empty()) return;  // Browser process only.
  // Let videos start when the user presses play on a service tile page
  // without an extra click inside the embedded view.
  if (!command_line->HasSwitch("autoplay-policy"))
    command_line->AppendSwitchWithValue("autoplay-policy", "no-user-gesture-required");
}

}  // namespace ovl
