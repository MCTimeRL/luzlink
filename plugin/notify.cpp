#include "notify.h"

#include "ui/feed.h"
#include "ui/style.h"

namespace luzlink {

void notify(const std::string& utf8, int tone, bool popup) {
    using luz::ui::Tone;
    const Tone t = tone == 1 ? Tone::Success : tone == 2 ? Tone::Warning : tone == 3 ? Tone::Error : Tone::Info;
    std::wstring w = luz::ui::wide(utf8);
    if (!w.empty()) w[0] = static_cast<wchar_t>(towupper(w[0]));
    luz::ui::feed().post(L"LUZLINK", w.c_str(), t, luz::ui::Icon::Player, popup);
}

}  // namespace luzlink
