#include "CppUE5Parse/GameTypes/RED/REDLocalizeText.h"

#include <optional>
#include <string_view>

namespace ue5parse {

namespace {

class LineReader {
public:
    explicit LineReader(std::string_view text) : text(text) {
        if (this->text.starts_with("\xEF\xBB\xBF"))
            this->text.remove_prefix(3);
    }

    std::optional<std::string> next() {
        if (text.empty())
            return std::nullopt;
        const std::size_t end = text.find_first_of("\r\n");
        std::string line(text.substr(0, end));
        if (end == std::string_view::npos) {
            text = {};
            return line;
        }
        const bool crlf = text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n';
        text.remove_prefix(end + (crlf ? 2 : 1));
        return line;
    }

private:
    std::string_view text;
};

}

std::vector<std::pair<std::string, std::string>> decodeREDLocalizeText(std::span<const std::byte> bytes) {
    std::vector<std::pair<std::string, std::string>> entries;
    LineReader reader(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    while (true) {
        std::optional<std::string> key = reader.next();
        if (!key)
            break;
        std::optional<std::string> value = reader.next();
        if (!value)
            break;
        entries.emplace_back(std::move(*key), std::move(*value));
    }
    return entries;
}

}
