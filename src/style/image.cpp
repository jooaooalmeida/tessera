// Tessera images: decoded pictures kept as Dear ImGui user textures (created, updated for GIF frames
// and destroyed through ImTextureData, so the renderer backend does the GPU work), a cache of pictures
// from the web, and draw::image(). Decoding and fetching happen on background threads; their results
// wait in a queue that images_frame() applies on the main thread, which alone touches ImageData.
#include "internal.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace ts {

namespace detail {
struct ImageData {
    image::State state = image::State::Loading;
    int w = 0, h = 0;
    std::vector<std::vector<uint8_t>> frames;   // RGBA, w * h * 4 each
    std::vector<int> delays;                    // ms per frame (GIF)
    int total_ms = 0;
    std::string error, source;
    ImTextureData* tex = nullptr;               // created on the main thread once decoded
    int shown = -1;                             // the frame in the texture
    double start = -1.0;                        // when it became ready (GIF timing)
    ~ImageData();
};
} // namespace detail

namespace {

// Options and the fetcher are read by worker threads.
std::mutex& options_mutex() { static std::mutex* m = new std::mutex(); return *m; }
image::Options& options_store() { static image::Options* o = new image::Options(); return *o; }
image::Fetcher& fetcher_store() { static image::Fetcher* f = new image::Fetcher(); return *f; }

// Finished work from the background threads, applied on the main thread.
struct ImageResult { std::weak_ptr<detail::ImageData> target; DecodedImage decoded; };
struct ResultQueue { std::mutex m; std::vector<ImageResult> items; };
ResultQueue& results() { static ResultQueue* q = new ResultQueue(); return *q; }

// Textures whose images went away, waiting for the backend to destroy them.
std::vector<ImTextureData*>& dying() { static std::vector<ImTextureData*> v; return v; }
// Pictures from the web, by URL. The cache holds them, so asking for the same URL every frame without
// keeping the handle is fine; one nobody has asked for in two minutes (and no handle holds) goes.
struct CachedImage { std::shared_ptr<detail::ImageData> data; double used = 0.0; };
std::unordered_map<std::string, CachedImage>& url_cache() { static std::unordered_map<std::string, CachedImage> m; return m; }
double image_clock() { return has_ctx() ? ctx().time : (ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0); }

void post_result(std::weak_ptr<detail::ImageData> target, DecodedImage d) {
    ResultQueue& q = results();
    std::lock_guard<std::mutex> lock(q.m);
    q.items.push_back({std::move(target), std::move(d)});
}

void decode_in_background(std::weak_ptr<detail::ImageData> target, std::vector<uint8_t> bytes) {
    image::Options o = image_fetch_options();
    std::thread([target, bytes = std::move(bytes), o]() mutable {
        post_result(target, decode_image(bytes.data(), bytes.size(), o.max_pixels, o.max_frames));
    }).detach();
}

std::shared_ptr<detail::ImageData> make_data(std::string source) {
    auto d = std::make_shared<detail::ImageData>();
    d->source = std::move(source);
    return d;
}

image::Image failed(std::string source, std::string why) {
    auto d = make_data(std::move(source));
    d->state = image::State::Failed;
    d->error = std::move(why);
    return image::Image(d);
}

void retire_texture(ImTextureData* tex) {
    if (!tex) return;
    if (!ImGui::GetCurrentContext()) return;   // no ImGui any more: its textures went with it
    tex->DestroyPixels();
    if (tex->Status == ImTextureStatus_WantCreate || tex->Status == ImTextureStatus_Destroyed) {   // never uploaded
        ImGui::UnregisterUserTexture(tex);
        IM_DELETE(tex);
        return;
    }
    tex->SetStatus(ImTextureStatus_WantDestroy);
    dying().push_back(tex);
}

// The texture of a ready image, made on first use, with the frame for now (GIFs advance with time).
void sync_texture(detail::ImageData& d) {
    if (d.state != image::State::Ready || d.frames.empty() || !ImGui::GetCurrentContext()) return;
    int frame = 0;
    if (d.frames.size() > 1 && d.total_ms > 0) {
        double t = has_ctx() ? ctx().time : ImGui::GetTime();
        if (d.start < 0.0) d.start = t;
        int ms = (int)(std::fmod((t - d.start) * 1000.0 * animation::speed(), (double)d.total_ms));
        for (size_t i = 0; i < d.delays.size(); i++) { if (ms < d.delays[i]) { frame = (int)i; break; } ms -= d.delays[i]; }
        keep_animating();
    }
    if (!d.tex) {
        if (!(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_RendererHasTextures)) {
            d.state = image::State::Failed;
            d.error = "the renderer backend doesn't support dynamic textures (Dear ImGui 1.92)";
            return;
        }
        d.tex = IM_NEW(ImTextureData)();
        d.tex->Create(ImTextureFormat_RGBA32, d.w, d.h);
        memcpy(d.tex->Pixels, d.frames[(size_t)frame].data(), d.frames[(size_t)frame].size());
        d.tex->UsedRect = {0, 0, (unsigned short)d.w, (unsigned short)d.h};
        ImGui::RegisterUserTexture(d.tex);
        d.shown = frame;
        return;
    }
    if (frame == d.shown || !d.tex->Pixels) return;
    memcpy(d.tex->Pixels, d.frames[(size_t)frame].data(), d.frames[(size_t)frame].size());
    d.shown = frame;
    if (d.tex->Status == ImTextureStatus_OK) {   // uploaded already: send the new frame
        ImTextureRect all = {0, 0, (unsigned short)d.w, (unsigned short)d.h};
        d.tex->Updates.push_back(all);
        d.tex->UpdateRect = all;
        d.tex->SetStatus(ImTextureStatus_WantUpdates);
    }
}

} // namespace

detail::ImageData::~ImageData() { retire_texture(tex); }

image::Options image_fetch_options() { std::lock_guard<std::mutex> lock(options_mutex()); return options_store(); }
image::Fetcher image_fetcher() { std::lock_guard<std::mutex> lock(options_mutex()); return fetcher_store(); }

// Every frame: apply finished decodes, and let go of textures the backend has destroyed.
void images_frame() {
    std::vector<ImageResult> done;
    {
        ResultQueue& q = results();
        std::lock_guard<std::mutex> lock(q.m);
        done.swap(q.items);
    }
    for (ImageResult& r : done) {
        std::shared_ptr<detail::ImageData> d = r.target.lock();
        if (!d) continue;   // nobody wants it any more
        if (!r.decoded.error.empty()) { d->state = image::State::Failed; d->error = r.decoded.error; continue; }
        d->w = r.decoded.w;
        d->h = r.decoded.h;
        d->frames = std::move(r.decoded.frames);
        d->delays = std::move(r.decoded.delays);
        d->total_ms = 0;
        for (int ms : d->delays) d->total_ms += ms;
        d->state = image::State::Ready;
        keep_animating();
    }
    double now = image_clock();
    static double last_prune = 0.0;
    if (now - last_prune > 5.0) {
        last_prune = now;
        auto& cache = url_cache();
        for (auto c = cache.begin(); c != cache.end();)
            c = c->second.data.use_count() == 1 && now - c->second.used > 120.0 ? cache.erase(c) : std::next(c);
    }
    auto& v = dying();
    for (size_t i = 0; i < v.size();) {
        ImTextureData* t = v[i];
        if (t->Status == ImTextureStatus_Destroyed || t->UnusedFrames > 600) {
            ImGui::UnregisterUserTexture(t);
            IM_DELETE(t);
            v.erase(v.begin() + (long)i);
        } else i++;
    }
    if (!done.empty() || !v.empty()) keep_animating();
}

// Tessera shut down: images apps still hold keep their data; textures already dying are let go.
void images_shutdown() {
    for (ImTextureData* t : dying()) { ImGui::UnregisterUserTexture(t); IM_DELETE(t); }
    dying().clear();
}

// ---------------------------------------------------------------------------------------------
// ts::image
// ---------------------------------------------------------------------------------------------
namespace image {

State Image::state() const { return d_ ? d_->state : State::Failed; }
ImVec2 Image::size() const { return d_ && d_->state == State::Ready ? ImVec2((float)d_->w, (float)d_->h) : ImVec2(0, 0); }
int Image::frames() const { return d_ ? std::max(1, (int)d_->frames.size()) : 0; }
const std::string& Image::error() const { static const std::string none; return d_ ? d_->error : none; }
const std::string& Image::source() const { static const std::string none; return d_ ? d_->source : none; }
ImTextureRef Image::texture() const {
    if (!d_) return ImTextureRef();
    sync_texture(*d_);
    return d_->tex ? d_->tex->GetTexRef() : ImTextureRef();
}

Image load(const char* path) {
    if (!path || !*path) return failed("", "no file given");
    auto d = make_data(path);
    std::weak_ptr<detail::ImageData> w = d;
    std::string p = path;
    Options o = options();
    std::thread([w, p, o] {
        std::ifstream f(std::filesystem::path(p), std::ios::binary);
        DecodedImage r;
        if (!f) r.error = "can't open " + p;
        else {
            std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (bytes.size() > (size_t)256 << 20) r.error = "the file is too large";
            else r = decode_image(bytes.data(), bytes.size(), o.max_pixels, o.max_frames);
        }
        post_result(w, std::move(r));
    }).detach();
    return Image(d);
}

Image from_memory(const void* data, size_t size) {
    if (!data || !size) return failed("", "no data given");
    auto d = make_data("");
    decode_in_background(d, std::vector<uint8_t>((const uint8_t*)data, (const uint8_t*)data + size));
    return Image(d);
}

Image from_pixels(const uint8_t* rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0 || width > 8192 || height > 8192) return failed("", "bad pixel data");
    auto d = make_data("");
    d->w = width;
    d->h = height;
    d->frames.emplace_back(rgba, rgba + (size_t)width * height * 4);
    d->delays.push_back(0);
    d->state = State::Ready;
    return Image(d);
}

Image from_url(std::string_view url_view) {
    std::string url(url_view);
    auto& cache = url_cache();
    auto it = cache.find(url);
    if (it != cache.end()) { it->second.used = image_clock(); return Image(it->second.data); }
    std::string why;
    if (!check_image_url(url, options().allow_http, &why)) return failed(url, why);
    auto d = make_data(url);
    cache[url] = CachedImage{d, image_clock()};
    std::weak_ptr<detail::ImageData> w = d;
    fetch_image_bytes(url, [w](std::vector<uint8_t> bytes, std::string error) {
        if (!error.empty()) { DecodedImage r; r.error = error; post_result(w, std::move(r)); return; }
        Options o = image_fetch_options();
        post_result(w, decode_image(bytes.data(), bytes.size(), o.max_pixels, o.max_frames));
    });
    return Image(d);
}

std::string url_for(std::string_view tmpl, std::string_view name) {
    std::string enc;
    for (unsigned char ch : name) {   // RFC 3986 unreserved characters stay, the rest is %XX
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '~') enc += (char)ch;
        else { char b[4]; snprintf(b, sizeof b, "%%%02X", ch); enc += b; }
    }
    if (enc == "." || enc == "..") enc = enc == "." ? "%2E" : "%2E%2E";   // never a path step
    std::string r(tmpl);
    for (const char* tok : {"{name}", "{id}"})
        for (size_t at; (at = r.find(tok)) != std::string::npos;) r.replace(at, strlen(tok), enc);
    return r;
}

void set_options(const Options& o) { std::lock_guard<std::mutex> lock(options_mutex()); options_store() = o; }
const Options& options() { return options_store(); }
void set_fetcher(Fetcher f) { std::lock_guard<std::mutex> lock(options_mutex()); fetcher_store() = std::move(f); }
void clear_cache() { url_cache().clear(); }

} // namespace image

// ---------------------------------------------------------------------------------------------
// draw::image
// ---------------------------------------------------------------------------------------------
void draw::image(const Box& b, const image::Image& img, const ImageOpts& o) {
    ImDrawList* dl = o.dl ? o.dl : ImGui::GetWindowDrawList();
    float rounding = o.rounding < 0.f ? style::rounding(style::Shape::Small) : o.rounding;
    image::State st = img.valid() ? img.state() : image::State::Failed;
    if (st == image::State::Loading) { if (o.placeholder) skeleton(b, rounding, dl); return; }
    ImTextureRef tex = st == image::State::Ready ? img.texture() : ImTextureRef();
    if (st != image::State::Ready || (!tex._TexData && tex._TexID == ImTextureID_Invalid)) {
        if (!o.placeholder) return;
        const Theme& t = ctx().theme;
        fill_rect(dl, b.min, b.max, col(t.raised, o.tint.w), rounding);
        if (std::min(b.w(), b.h()) >= 14_dp) icon_centered(dl, b.center(), std::min(16_dp, std::min(b.w(), b.h()) * 0.5f), col(t.faint, o.tint.w), TS_ICON_IMAGE_OFF);
        return;
    }
    ImVec2 sz = img.size();
    ImVec2 uv0(0, 0), uv1(1, 1);
    Box at = b;
    if (o.fit != Fit::Stretch && sz.x > 0.f && sz.y > 0.f) {
        float ia = sz.x / sz.y, ba = b.w() / std::max(1.f, b.h());
        if (o.fit == Fit::Cover) {   // fill the box, cropping the picture's overflow
            if (ia > ba) { float k = ba / ia; uv0.x = (1.f - k) * 0.5f; uv1.x = 1.f - uv0.x; }
            else { float k = ia / ba; uv0.y = (1.f - k) * 0.5f; uv1.y = 1.f - uv0.y; }
        } else {                     // the whole picture, letterboxed
            ImVec2 fit = ia > ba ? ImVec2(b.w(), b.w() / ia) : ImVec2(b.h() * ia, b.h());
            at = Box::at(ImVec2(std::round(b.center().x - fit.x * 0.5f), std::round(b.center().y - fit.y * 0.5f)), fit);
        }
    }
    rigid_begin(dl, &at);   // right-to-left layout: a picture moves, it isn't flipped
    dl->AddImageRounded(tex, at.min, at.max, uv0, uv1, col(o.tint), rounding);
    rigid_end();
}

} // namespace ts
