#pragma once
// ts::image: pictures from files, memory or the web (PNG, JPEG, BMP and animated GIF), kept as
// textures through Dear ImGui's own texture system, so they work with every renderer backend that
// supports ImGui 1.92's dynamic textures (all the official ones do).
//   auto avatar = ts::image::from_url(ts::image::url_for("https://cdn.example.com/u/{name}.png", user));
//   ts::draw::image(box, avatar, {.rounding = box.h() * 0.5f});
//
// Images from the web are untrusted: only https (http when allowed), a size limit, a pixel limit,
// a timeout, decoding off the main thread, and names put into URLs percent-encoded (url_for). They
// are never written into configs: a config carries names or ids, and the app turns them into URLs.
#include "core.h"

#include <cstdint>

namespace ts {
namespace detail { struct ImageData; }

namespace image {

// Where an image is in its life.
enum class State : uint8_t {
    Loading,   // being read, fetched or decoded
    Ready,     // ready to draw
    Failed,    // couldn't be loaded; error() says why
};

// A picture Tessera keeps as a texture. A cheap handle: copies share the picture, and the texture goes
// once no handle (or cache) holds it. An empty handle draws nothing.
class Image {
public:
    Image() = default;
    explicit Image(std::shared_ptr<detail::ImageData> d) : d_(std::move(d)) {}
    bool valid() const { return d_ != nullptr; }
    State state() const;
    bool ready() const { return state() == State::Ready; }
    ImVec2 size() const;               // pixels (0, 0 until it's ready)
    int frames() const;                // 1 for a still picture, more for an animated GIF
    const std::string& error() const;  // why it failed ("" otherwise)
    const std::string& source() const; // the path or URL it came from ("" from memory)
    // The texture of the frame to draw now (animated GIFs advance with time while they're drawn).
    // Invalid until ready. For ImGui::Image() or ImDrawList::AddImage().
    ImTextureRef texture() const;
    detail::ImageData* data() const { return d_.get(); }   // the shared state (opaque)

private:
    std::shared_ptr<detail::ImageData> d_;   // the shared picture
};

// A picture file (read and decoded off the main thread).
Image load(const char* path);
// Encoded bytes (PNG, JPEG, BMP, GIF), copied.
Image from_memory(const void* data, size_t size);
// Raw RGBA pixels, 4 bytes each, row after row, copied.
Image from_pixels(const uint8_t* rgba, int width, int height);
// A picture on the web, fetched in the background (see Options). The same URL gives the same
// picture: the cache keeps it while it's asked for (and two minutes after), so asking every frame
// without keeping the handle is fine.
Image from_url(std::string_view url);
// A URL from a template and a name: every "{name}" becomes the name percent-encoded, so a name can't
// change the URL's path or query ("a/b?c" -> "a%2Fb%3Fc"). Also "{id}" for an id, the same way.
//   url_for("https://cdn.example.com/avatars/{name}.png", "nova")
std::string url_for(std::string_view url_template, std::string_view name);

// How pictures from the web are fetched.
struct Options {
    bool allow_http = false;               // plain http too (https only by default)
    size_t max_bytes = 8u << 20;           // downloads larger than this fail (8 MB)
    int max_pixels = 4096 * 4096;          // pictures with more pixels (per frame) fail before decoding
    int max_frames = 512;                  // animated GIFs with more frames fail
    int timeout_ms = 15000;                // a fetch that takes longer fails
    int max_parallel = 4;                  // fetches at once; more wait their turn
};
void set_options(const Options& o);
const Options& options();
// Replace the built-in fetching (WinHTTP on Windows, curl elsewhere, run without a shell) with the
// app's own: called on a background thread with a URL that passed the checks above; call done()
// once, from any thread, with the bytes or an error. The size and pixel limits still apply.
using Fetcher = std::function<void(const std::string& url, std::function<void(std::vector<uint8_t> bytes, std::string error)> done)>;
void set_fetcher(Fetcher fetcher);
// Forget every cached picture fetched from the web (handles you keep stay valid).
void clear_cache();

} // namespace image
} // namespace ts
