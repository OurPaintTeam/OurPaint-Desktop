#ifndef OURPAINT_RENDER_DEFAULT_FONT_H_
#define OURPAINT_RENDER_DEFAULT_FONT_H_

#include <cstddef>
#include <span>

namespace render::text {

std::span<const std::byte> defaultFontData() noexcept;

}

#endif // ! OURPAINT_RENDER_DEFAULT_FONT_H_