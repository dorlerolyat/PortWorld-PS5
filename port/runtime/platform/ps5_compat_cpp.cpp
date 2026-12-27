// (ps5) C++ compatibility stubs for desktop shell symbols not built on PS5.
#include "ui/shell/host/shell_themes.h"

namespace shell {
const std::vector<ThemeChoice> &ModThemes() {
    static const std::vector<ThemeChoice> empty;
    return empty;
}
}
