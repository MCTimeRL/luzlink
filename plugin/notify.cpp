#include "notify.h"

#include "ui/feed.h"
#include "ui/style.h"
#include "zh.h"

namespace luzlink {

void notify(const std::string& utf8, int tone, bool popup) {
    using luz::ui::Tone;
    const Tone t = tone == 1 ? Tone::Success : tone == 2 ? Tone::Warning : tone == 3 ? Tone::Error : Tone::Info;
    const std::string shown = zh::text(utf8);
    std::wstring w = luz::ui::wide(shown);
    if (!w.empty() && !zh::on()) w[0] = static_cast<wchar_t>(towupper(w[0]));
    luz::ui::feed().post(L"LUZLINK", w.c_str(), t, luz::ui::Icon::Player, popup);
}

}  // namespace luzlink
