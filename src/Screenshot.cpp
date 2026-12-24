#include "Screenshot.hpp"

#include "App.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <ctime>
#include <cstring>
#include <thread>
#include <vector>

using namespace geode::prelude;

namespace metro::screenshot {

namespace {

bool g_requested = false;

asp::fs::Path folder() { return Mod::get()->getSaveDir() / "screenshots"; }

asp::fs::Path newFile() {
    std::time_t const stamp = std::time(nullptr);
    char name[64] = "screenshot";
    if (auto const* t = std::localtime(&stamp)) std::strftime(name, sizeof name, "MetroHack %Y-%m-%d %H-%M-%S", t);
    asp::fs::Path path = folder() / (std::string(name) + ".png");
    for (int i = 2; path.exists(); ++i) {
        path = folder() / (std::string(name) + " " + std::to_string(i) + ".png");
    }
    return path;
}

/// `pixels`: RGBA, bottom row first, as OpenGL returns them.
bool copyToClipboard(std::vector<unsigned char> const& pixels, int width, int height) {
    // Windows bitmaps are bottom-up as well, but BGRA.
    auto* memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + pixels.size());
    if (!memory) return false;
    auto* data = static_cast<unsigned char*>(GlobalLock(memory));
    if (!data) {
        GlobalFree(memory);
        return false;
    }
    BITMAPINFOHEADER header{};
    header.biSize = sizeof header;
    header.biWidth = width;
    header.biHeight = height;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    std::memcpy(data, &header, sizeof header);
    data += sizeof header;
    for (size_t i = 0; i < pixels.size(); i += 4) {
        data[i] = pixels[i + 2];
        data[i + 1] = pixels[i + 1];
        data[i + 2] = pixels[i];
        data[i + 3] = 255;
    }
    GlobalUnlock(memory);
    bool copied = false;
    if (OpenClipboard(nullptr)) {
        copied = EmptyClipboard() && SetClipboardData(CF_DIB, memory);
        CloseClipboard();
    }
    if (!copied) GlobalFree(memory); // otherwise the clipboard owns it now
    return copied;
}

bool saveAsPng(std::vector<unsigned char> const& pixels, int width, int height, asp::fs::Path const& path) {
    if (!file::createDirectoryAll(folder())) return false;
    size_t const row = size_t(width) * 4;
    std::vector<unsigned char> flipped(pixels.size());
    for (size_t y = 0; y < size_t(height); ++y) {
        std::memcpy(&flipped[y * row], &pixels[(size_t(height) - 1 - y) * row], row);
    }
    CCImage image;
    return image.initWithImageData(flipped.data(), int(flipped.size()), CCImage::kFmtRawData, width, height, 8, 0) &&
        image.saveToFile(path.string().c_str(), true);
}

} // namespace

void request() { g_requested = true; }

void capture(bool menuDrawn) {
    static auto& mode = option("screenshot.output", "mode");
    static auto& withMenu = option("screenshot.output", "menu");
    if (!g_requested || withMenu.asBool() != menuDrawn) return;
    g_requested = false;

    GLint view[4] = {};
    glGetIntegerv(GL_VIEWPORT, view);
    int const width = view[2], height = view[3];
    if (width <= 0 || height <= 0) return;
    std::vector<unsigned char> pixels(size_t(width) * size_t(height) * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(view[0], view[1], width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;

    // Compressing takes long enough to drop frames, so it happens on the side.
    bool const copy = mode.asInt() != 2, save = mode.asInt() != 1;
    std::thread([pixels = std::move(pixels), width, height, copy, save, path = newFile()] {
        bool const copied = !copy || copyToClipboard(pixels, width, height);
        bool const saved = !save || saveAsPng(pixels, width, height, path);
        queueInMainThread([copied, saved, copy, save] {
            char const* text = !saved ? "Could not save the screenshot"
                : !copied             ? "Could not copy the screenshot"
                : copy && save        ? "Screenshot saved and copied"
                : save                ? "Screenshot saved"
                                      : "Screenshot copied";
            Notification::create(text, saved && copied ? NotificationIcon::Success : NotificationIcon::Error)->show();
        });
    }).detach();
}

void openFolder() {
    (void)file::createDirectoryAll(folder());
    file::openFolder(folder());
}

} // namespace metro::screenshot
