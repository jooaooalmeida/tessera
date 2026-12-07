// Tessera image decoding: stb_image (third_party/stb, pinned), built with only the formats Tessera
// needs (PNG, JPEG, BMP, GIF) and a dimension cap, since pictures from the web are untrusted input.
// Its functions are static, so an app's own copy of stb_image doesn't clash with this one.
#include "internal.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 8192
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wsign-compare"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4244 4245 4456 4457 4701 4703)
#endif
#include "stb/stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <cstring>

namespace ts {

DecodedImage decode_image(const uint8_t* data, size_t size, int max_pixels, int max_frames) {
    DecodedImage r;
    if (!data || size < 8 || size > (size_t)INT32_MAX) { r.error = "not a picture"; return r; }
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(data, (int)size, &w, &h, &comp)) { r.error = "not a PNG, JPEG, BMP or GIF picture"; return r; }
    if (w <= 0 || h <= 0 || (long long)w * h > (long long)max_pixels) { r.error = "the picture is too large"; return r; }
    bool gif = memcmp(data, "GIF8", 4) == 0;
    if (gif) {
        int* delays = nullptr;
        int z = 0;
        stbi_uc* px = stbi_load_gif_from_memory(data, (int)size, &delays, &w, &h, &z, &comp, 4);
        if (!px) { r.error = stbi_failure_reason() ? stbi_failure_reason() : "can't decode the GIF"; return r; }
        if (z <= 0 || z > max_frames) { stbi_image_free(px); STBI_FREE(delays); r.error = "the GIF has too many frames"; return r; }
        size_t frame = (size_t)w * h * 4;
        for (int i = 0; i < z; i++) {
            r.frames.emplace_back(px + frame * (size_t)i, px + frame * (size_t)(i + 1));
            int d = delays ? delays[i] : 100;
            r.delays.push_back(d < 20 ? 100 : d);   // browsers treat tiny delays as 100 ms
        }
        stbi_image_free(px);
        STBI_FREE(delays);
    } else {
        stbi_uc* px = stbi_load_from_memory(data, (int)size, &w, &h, &comp, 4);
        if (!px) { r.error = stbi_failure_reason() ? stbi_failure_reason() : "can't decode the picture"; return r; }
        r.frames.emplace_back(px, px + (size_t)w * h * 4);
        r.delays.push_back(0);
        stbi_image_free(px);
    }
    r.w = w;
    r.h = h;
    return r;
}

} // namespace ts
