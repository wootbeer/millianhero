// The launcher's background: space. A still sky with a hint of a nebula, three
// layers of stars that drift sideways very slowly, the near ones a little
// faster, a dim planet at the bottom right and a small moon at the top left.
// All of it is drawn here at startup; there are no image files. It's freed
// once a game runs, as the launcher doesn't come back.
#include "bmh_launcher_art.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "recompui/recompui.h"
#include "base/ui_launcher.h"
#include "elements/ui_image.h"

namespace {
    using namespace recompui;

    constexpr int kSkyWidth = 960, kSkyHeight = 540;
    constexpr int kStarsWidth = 1920, kStarsHeight = 1080;
    constexpr int kCopies = 4; // of a layer side by side: three are enough for 48:9

    struct LayerLook {
        int stars;
        float smallest, largest; // radius in pixels at 1080p
        float brightness;
        double period;           // seconds to drift by one image's width
    };
    constexpr LayerLook kLayers[] = {
        { 900, 0.80f, 1.10f, 0.50f, 5400.0 },
        { 260, 1.00f, 1.50f, 0.80f, 3300.0 },
        { 60, 1.40f, 2.30f, 1.00f, 2100.0 },
    };
    constexpr size_t kLayerCount = sizeof(kLayers) / sizeof(kLayers[0]);

    Element* strips[kLayerCount] = {};
    std::chrono::steady_clock::time_point start_time;

    float smooth(float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    float lattice(int x, int y, uint32_t seed) {
        uint32_t h = (uint32_t)x * 0x8DA6B343u ^ (uint32_t)y * 0xD8163841u ^ seed * 0xCB1AB31Fu;
        h = (h ^ (h >> 13)) * 0x5BD1E995u;
        return (float)((h ^ (h >> 15)) & 0xFFFF) / 65535.0f;
    }

    // Soft noise, 0 to 1.
    float noise(float x, float y, uint32_t seed) {
        float sum = 0.0f, weight = 0.5f, total = 0.0f;
        for (int octave = 0; octave < 4; octave++) {
            const float fx = std::floor(x), fy = std::floor(y);
            const int ix = (int)fx, iy = (int)fy;
            const float u = smooth(x - fx), v = smooth(y - fy);
            const float top = lattice(ix, iy, seed) * (1.0f - u) + lattice(ix + 1, iy, seed) * u;
            const float bottom = lattice(ix, iy + 1, seed) * (1.0f - u) + lattice(ix + 1, iy + 1, seed) * u;
            sum += (top * (1.0f - v) + bottom * v) * weight;
            total += weight;
            weight *= 0.5f;
            x = x * 2.0f + 17.3f;
            y = y * 2.0f + 9.1f;
        }
        return sum / total;
    }

    // Colors of 0 to 1 and an opacity; the UI wants them multiplied by it.
    struct Picture {
        int width, height;
        std::vector<float> values;
        Picture(int width, int height) : width(width), height(height), values((size_t)width * height * 4, 0.0f) {}
        float* at(int x, int y) { return &values[((size_t)y * width + x) * 4]; }

        // Rounded with a little noise, or the dark gradients show steps.
        void queue(const std::string& name) const {
            std::mt19937 rng{ 7 };
            std::vector<char> bytes(values.size());
            for (size_t i = 0; i < values.size(); i += 4) {
                const float dither = (float)(rng() & 0xFFFF) / 65536.0f;
                for (int c = 0; c < 4; c++) {
                    const float value = values[i + c] * 255.0f;
                    const float rounded = std::floor(value + (value <= 0.0f || value >= 255.0f ? 0.0f : dither));
                    bytes[i + c] = (char)(uint8_t)std::clamp(rounded, 0.0f, 255.0f);
                }
                for (int c = 0; c < 3; c++) {
                    bytes[i + c] = (char)std::min((uint8_t)bytes[i + c], (uint8_t)bytes[i + 3]);
                }
            }
            queue_image_from_bytes_rgba32(name, bytes, (uint32_t)width, (uint32_t)height);
            release_image_after_launcher(name);
        }
    };

    void draw_sky(const std::string& name) {
        Picture sky(kSkyWidth, kSkyHeight);
        for (int y = 0; y < kSkyHeight; y++) {
            for (int x = 0; x < kSkyWidth; x++) {
                const float down = (float)y / kSkyHeight;
                const float across = (float)x / kSkyWidth;
                // A faint band from the bottom left to the top right.
                const float off = (down - (0.95f - across * 0.8f)) * 2.4f;
                const float band = std::exp(-off * off);
                const float cloud = smooth((noise(across * 5.0f, down * 3.0f, 1) - 0.35f) * 1.9f) * band;
                const float violet = noise(across * 3.0f, down * 2.0f, 2);
                float* p = sky.at(x, y);
                p[0] = 0.012f + 0.010f * down + cloud * (0.030f + 0.050f * violet);
                p[1] = 0.018f + 0.016f * down + cloud * 0.040f;
                p[2] = 0.050f + 0.045f * down + cloud * 0.105f;
                p[3] = 1.0f;
            }
        }
        sky.queue(name);
    }

    // Its left and right edges meet.
    void draw_stars(const std::string& name, const LayerLook& look, uint32_t seed) {
        Picture stars(kStarsWidth, kStarsHeight);
        std::mt19937 rng{ seed };
        auto unit = [&] { return (float)(rng() >> 8) / 16777216.0f; };
        for (int i = 0; i < look.stars; i++) {
            const float cx = unit() * kStarsWidth, cy = unit() * kStarsHeight;
            const float size = unit();
            const float radius = look.smallest + (look.largest - look.smallest) * size * size;
            const float light = look.brightness * (0.35f + 0.65f * unit());
            // White, some of them bluish or warm.
            const float tint = unit();
            const float red = tint < 0.35f ? 0.72f : 1.0f;
            const float green = tint < 0.35f ? 0.84f : tint > 0.85f ? 0.86f : 0.97f;
            const float blue = tint > 0.85f ? 0.68f : 1.0f;
            const int reach = (int)std::ceil(radius * 3.5f);
            for (int y = std::max((int)cy - reach, 0); y <= std::min((int)cy + reach, kStarsHeight - 1); y++) {
                for (int x = (int)cx - reach; x <= (int)cx + reach; x++) {
                    const float dx = ((float)x + 0.5f - cx) / radius, dy = ((float)y + 0.5f - cy) / radius;
                    const float a = light * std::exp(-0.7f * (dx * dx + dy * dy));
                    float* p = stars.at((x + kStarsWidth) % kStarsWidth, y);
                    p[0] = std::min(p[0] + a * red, 1.0f);
                    p[1] = std::min(p[1] + a * green, 1.0f);
                    p[2] = std::min(p[2] + a * blue, 1.0f);
                    p[3] = std::min(p[3] + a, 1.0f);
                }
            }
        }
        stars.queue(name);
    }

    struct PlanetLook {
        int size;                // of the picture
        float radius;            // of half of it
        float color[3], dark[3]; // lit, in its darker bands
        float glow[3];           // the air around it
        float glow_strength;
        float bands;             // 0: spots instead
        uint32_t seed;
    };

    void draw_planet(const std::string& name, const PlanetLook& look) {
        Picture planet(look.size, look.size);
        const float half = look.size / 2.0f;
        const float light[3] = { -0.62f, -0.60f, 0.50f }; // from the top left, a little in front
        for (int y = 0; y < look.size; y++) {
            for (int x = 0; x < look.size; x++) {
                const float px = ((float)x + 0.5f - half) / (half * look.radius);
                const float py = ((float)y + 0.5f - half) / (half * look.radius);
                const float r = std::sqrt(px * px + py * py);
                float* p = planet.at(x, y);
                const float inside = std::clamp((1.0f - r) * half * look.radius + 0.5f, 0.0f, 1.0f);
                if (inside > 0.0f) {
                    const float pz = std::sqrt(std::max(1.0f - r * r, 0.0f));
                    const float lit = smooth((px * light[0] + py * light[1] + pz * light[2] + 0.12f) / 1.05f);
                    // Bands lie along a tilted axis.
                    const float along = px * 0.94f - py * 0.34f, up = px * 0.34f + py * 0.94f;
                    const float n = look.bands > 0.0f
                        ? noise(along * 1.2f / (0.35f + pz), up * look.bands + noise(along * 2.0f, up * 3.0f, look.seed) * 1.3f, look.seed + 1)
                        : noise(along * 5.0f / (0.6f + pz), up * 5.0f / (0.6f + pz), look.seed);
                    const float mix = smooth((n - 0.25f) * 2.0f);
                    const float rim = std::pow(1.0f - pz, 3.0f) * lit * look.glow_strength * 1.6f;
                    for (int c = 0; c < 3; c++) {
                        const float surface = look.dark[c] + (look.color[c] - look.dark[c]) * mix;
                        p[c] = std::clamp(surface * (0.035f + 0.965f * lit) + look.glow[c] * rim, 0.0f, 1.0f) * inside;
                    }
                    p[3] = inside;
                }
                if (inside < 1.0f && look.glow_strength > 0.0f) {
                    // The air past its edge, on the lit side.
                    const float edge = (1.0f / look.radius) - 1.0f;
                    const float out = std::clamp(1.0f - (r - 1.0f) / edge, 0.0f, 1.0f);
                    const float side = smooth((px * light[0] + py * light[1]) / r * 0.7f + 0.35f);
                    const float a = out * out * out * side * look.glow_strength * (1.0f - inside);
                    for (int c = 0; c < 3; c++) {
                        p[c] += look.glow[c] * a;
                    }
                    p[3] += a;
                }
            }
        }
        planet.queue(name);
    }

    // Whether (x, y) from a star's middle is in it: five points, `size` from the middle.
    bool in_star(float x, float y, float size) {
        const float r = std::sqrt(x * x + y * y);
        const float turn = 6.2831853f / 5.0f;
        float angle = std::fmod(std::atan2(x, -y) + 6.2831853f * 2.0f, turn);
        angle = std::min(angle, turn - angle); // from the nearest point
        // The line from a point to the notch beside it.
        const float inner = size * 0.382f;
        const float nx = inner * std::cos(turn / 2.0f), ny = inner * std::sin(turn / 2.0f);
        const float px = r * std::cos(angle), py = r * std::sin(angle);
        return (nx - size) * py - ny * (px - size) >= 0.0f;
    }

    void draw_flag(const std::string& name, char version) {
        constexpr int width = 144, height = 96, samples = 4;
        constexpr float corner = 10.0f;
        Picture flag(width, height);
        for (int i = 0; i < width * samples * height * samples; i++) {
            const int sx = i % (width * samples), sy = i / (width * samples);
            const float x = ((float)sx + 0.5f) / samples, y = ((float)sy + 0.5f) / samples;
            const float past_x = std::max(std::fabs(x - width / 2.0f) - (width / 2.0f - corner), 0.0f);
            const float past_y = std::max(std::fabs(y - height / 2.0f) - (height / 2.0f - corner), 0.0f);
            if (past_x * past_x + past_y * past_y > corner * corner) {
                continue;
            }
            float r = 1.0f, g = 1.0f, b = 1.0f;
            const float mx = x - width / 2.0f, my = y - height / 2.0f;
            if (version == 'j') {
                if (mx * mx + my * my < 29.0f * 29.0f) {
                    r = 0.74f; g = 0.0f; b = 0.18f;
                }
            }
            else if (version == 'e') {
                r = 0.0f; g = 0.20f; b = 0.60f;
                for (int star = 0; star < 12; star++) {
                    const float a = 6.2831853f * (float)star / 12.0f;
                    if (in_star(mx - 32.0f * std::cos(a), my - 32.0f * std::sin(a), 8.5f)) {
                        r = 1.0f; g = 0.80f; b = 0.0f;
                    }
                }
            }
            else {
                const float stripe = height / 13.0f;
                if (x < 60.0f && y < stripe * 7.0f) {
                    r = 0.04f; g = 0.19f; b = 0.38f;
                    // Fewer, larger stars than the real one's fifty: it's shown small.
                    const int row = (int)(y / (stripe * 7.0f / 5.0f));
                    const float cy = ((float)row + 0.5f) * stripe * 7.0f / 5.0f;
                    for (int star = 0; star < 6 - row % 2; star++) {
                        if (in_star(x - (5.0f + (float)(row % 2) * 5.0f + (float)star * 10.0f), y - cy, 4.4f)) {
                            r = g = b = 1.0f;
                        }
                    }
                }
                else if ((int)(y / stripe) % 2 == 0) {
                    r = 0.70f; g = 0.10f; b = 0.18f;
                }
            }
            float* p = flag.at(sx / samples, sy / samples);
            constexpr float part = 1.0f / (samples * samples);
            p[0] += r * part;
            p[1] += g * part;
            p[2] += b * part;
            p[3] += part;
        }
        flag.queue(name);
    }

    void fill(Element* element) {
        element->set_position(Position::Absolute);
        element->set_top(0);
        element->set_left(0);
        element->set_width(100.0f, Unit::Percent);
        element->set_height(100.0f, Unit::Percent);
    }

    // Its middle at left and top, height as high, in percent of the window.
    void add_planet(ContextId context, Element* parent, const std::string& name, float left, float top, float height) {
        Image* image = context.create_element<Image>(parent, name);
        image->set_position(Position::Absolute);
        image->set_left(left, Unit::Percent);
        image->set_top(top, Unit::Percent);
        image->set_height(height, Unit::Percent);
        image->set_width_auto();
        image->set_translate_2D(-50.0f, -50.0f, Unit::Percent);
    }
}

void bmh::launcher_art::init(LauncherMenu* menu) {
    ContextId context = get_current_context();
    Element* background = menu->get_background_wrapper();
    background->set_overflow(Overflow::Hidden);

    draw_sky("?/bmh/sky");
    fill(context.create_element<Image>(background, "?/bmh/sky"));

    for (size_t i = 0; i < kLayerCount; i++) {
        const std::string name = "?/bmh/stars" + std::to_string(i);
        draw_stars(name, kLayers[i], 100 + (uint32_t)i);
        Element* strip = context.create_element<Element>(background, 0, "div", false);
        strip->set_position(Position::Absolute);
        strip->set_top(0);
        strip->set_left(0);
        strip->set_height(100.0f, Unit::Percent);
        strip->set_width_auto();
        strip->set_display(Display::Flex);
        strip->set_flex_direction(FlexDirection::Row);
        for (int copy = 0; copy < kCopies; copy++) {
            Image* image = context.create_element<Image>(strip, name);
            image->set_height(100.0f, Unit::Percent);
            image->set_width_auto();
            image->set_flex_shrink(0.0f);
        }
        strips[i] = strip;
    }

    // In front of the stars, dim, so the menu stays what's read.
    draw_planet("?/bmh/planet", { 1024, 0.84f, { 0.13f, 0.20f, 0.35f }, { 0.06f, 0.10f, 0.21f }, { 0.28f, 0.46f, 0.80f }, 0.22f, 4.5f, 11 });
    draw_planet("?/bmh/moon", { 192, 0.96f, { 0.36f, 0.33f, 0.37f }, { 0.20f, 0.18f, 0.23f }, { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, 23 });
    add_planet(context, background, "?/bmh/planet", 90.0f, 96.0f, 88.0f);
    add_planet(context, background, "?/bmh/moon", 13.0f, 21.0f, 6.5f);

    start_time = std::chrono::steady_clock::now();
}

const char* bmh::launcher_art::flag(const char* version) {
    static bool drawn = false;
    if (!drawn) {
        drawn = true;
        draw_flag("?/bmh/flag_us", 'u');
        draw_flag("?/bmh/flag_jp", 'j');
        draw_flag("?/bmh/flag_eu", 'e');
    }
    return version[0] == 'j' ? "?/bmh/flag_jp" : version[0] == 'e' ? "?/bmh/flag_eu" : "?/bmh/flag_us";
}

void bmh::launcher_art::update() {
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
    for (size_t i = 0; i < kLayerCount; i++) {
        if (strips[i] != nullptr) {
            const double phase = std::fmod(seconds / kLayers[i].period, 1.0);
            strips[i]->set_translate_2D((float)(-100.0 / kCopies * phase), 0.0f, Unit::Percent);
        }
    }
}
