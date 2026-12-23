file(READ "${INPUT}" hex HEX)

string(REGEX REPLACE "(..)" "0x\\1," bytes "${hex}")

string(REPEAT "0x..," 16 row)
string(REGEX REPLACE "(${row})" "\\1\n" bytes "${bytes}")

file(WRITE "${OUTPUT}" [=[
#include "DefaultFont.h"

namespace render::text {

std::span<const std::byte> defaultFontData() noexcept {
    static constexpr unsigned char data[] = {
]=] "${bytes}\n" [=[
    };

    return std::as_bytes(std::span{data});
}

}  // namespace render::text
]=])