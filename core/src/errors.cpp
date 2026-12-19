#include <string>

#include "sqn/formula.h"

namespace sqn {

const ErrorInfo& errorInfo(ErrorId id) {
    for (const ErrorInfo& e : kErrorCatalog)
        if (e.id == id) return e;
    return kErrorCatalog[0];  // unreachable: every ErrorId is in the table
}

std::string renderMessage(ErrorId id, const std::vector<std::string>& args, char lang) {
    const ErrorInfo& info = errorInfo(id);
    const std::string_view tpl = lang == 'd' ? info.messageDe : info.messageEn;
    const std::string_view params = info.params;
    std::string out;
    out.reserve(tpl.size() + 16);
    for (size_t i = 0; i < tpl.size(); ++i) {
        const size_t close = tpl[i] == '{' ? tpl.find('}', i) : std::string_view::npos;
        if (close == std::string_view::npos) {
            out += tpl[i];
            continue;
        }
        // Look the name up in the '|'-separated params list; its index is the index into args.
        const std::string_view name = tpl.substr(i + 1, close - i - 1);
        size_t index = 0, start = 0;
        bool found = false;
        while (start <= params.size() && !params.empty()) {
            size_t bar = params.find('|', start);
            if (bar == std::string_view::npos) bar = params.size();
            if (params.substr(start, bar - start) == name) {
                found = true;
                break;
            }
            ++index;
            start = bar + 1;
        }
        if (found && index < args.size()) out += args[index];
        i = close;
    }
    return out;
}

Diagnostic makeDiagnostic(ErrorId id, int pos, int length, std::vector<std::string> args) {
    Diagnostic d;
    d.pos = pos;
    d.length = length < 1 ? 1 : length;
    d.id = id;
    d.code = errorInfo(id).code;
    d.message = renderMessage(id, args, 'e');
    d.args = std::move(args);
    return d;
}

}  // namespace sqn
