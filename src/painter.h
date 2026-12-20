// painter.h - turns "sphere here, glow there" into triangles and hands them to a Screen.
// OOP topics: encapsulation, composition (a Painter HAS a Screen), static members, overloading (text).
#pragma once

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "screen.h"
#include "surfaces.h"
#include "vec3.h"

struct View {                 // where the camera is
    Vec3 target;
    double distance = 50, yaw = 25, pitch = 30;   // angles in degrees
};

class Painter {
public:
    explicit Painter(Screen& screen) : screen(screen) {}

    // Call once, when the screen is ready to draw.
    void setup() {
        std::vector<std::string> names = styles();
        names.push_back("sky");
        std::vector<Picture> pictures(names.size());
        std::vector<std::thread> workers;
        for (std::size_t i = 0; i < names.size(); i++) {
            pictures[i] = screen.ready(names[i]);
            if (pictures[i].w) continue;
            // Paint every surface at the same time, one thread each.
            workers.emplace_back([&pictures, &names, i] { pictures[i] = paint(names[i]); });
        }
        for (std::thread& t : workers) t.join();
        for (std::size_t i = 0; i < names.size(); i++) textures[names[i]] = screen.addTexture(pictures[i], true);
        glowTexture = screen.addTexture(paintGlow(), false);
        ringTexture = screen.addTexture(paintRing(), false);
        fine = makeBall(72, 48);
        coarse = makeBall(32, 20);

        std::mt19937 rng(7);
        std::uniform_real_distribution<double> unit(0, 1);
        for (int i = 0; i < 2600; i++) {
            double y = 2 * unit(rng) - 1, a = 2 * PI * unit(rng), r = std::sqrt(1 - y * y), b = std::pow(unit(rng), 5);
            Colour tint = Surface::mix(Colour(1, 0.82, 0.66), Colour(0.72, 0.84, 1), unit(rng));
            stars.push_back(Dot{Vec3(r * std::cos(a), y, r * std::sin(a)), tint * (0.35 + 0.65 * b), 1.3 + 2.8 * b});
        }
    }

    void begin(int w, int h, double pixelScale, const View& view, const Vec3& sun) {
        width = w; height = h; scale = pixelScale; light = sun;
        screen.clear(w, h);
        double yaw = view.yaw * PI / 180, pitch = view.pitch * PI / 180;
        back = Vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
        right = Vec3(std::cos(yaw), 0, -std::sin(yaw));
        up = Vec3(back.y * right.z - back.z * right.y, back.z * right.x - back.x * right.z, back.x * right.y - back.y * right.x);
        eye = view.target + back * view.distance;

        // Camera matrix. Places are measured from the eye, so only turning and perspective are left.
        const double nearest = 0.2, furthest = 2000, zoomX = ZOOM * h / w;
        const double p = (furthest + nearest) / (nearest - furthest), q = 2 * furthest * nearest / (nearest - furthest);
        const double m[16] = {right.x * zoomX, up.x * ZOOM, back.x * p, -back.x, right.y * zoomX, up.y * ZOOM, back.y * p, -back.y,
                              right.z * zoomX, up.z * ZOOM, back.z * p, -back.z, 0, 0, q, 0};
        const double flat[16] = {2.0 / w, 0, 0, 0, 0, -2.0 / h, 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};
        for (int i = 0; i < 16; i++) { world[i] = float(m[i]); page[i] = float(flat[i]); }
        drawSky();
    }

    void end() { flush(); }

    void sphere(const Vec3& pos, double radius, const std::string& style, double spin, double tilt, bool lit) {
        use(textures[style], SOLID, true, true, world);
        drawBall(pixels(pos, radius) > 45 * scale ? fine : coarse, pos - eye, radius, spin, tilt, lit);
    }

    // A soft round light that always faces the camera and adds to what is behind it.
    void glow(const Vec3& pos, double size, const Colour& c, double strength) {
        use(glowTexture, ADD, true, false, world);
        spot(pos - eye, size, c, strength);
    }

    // Flat ring with the planet's own shadow falling across it.
    void ring(const Vec3& pos, double planet, double inner, double outer, double tilt) {
        use(ringTexture, FADE, true, false, world);
        double t = -tilt * PI / 180;
        Vec3 a(std::cos(t), std::sin(t), 0), b(0, 0, 1), away = (pos - light).unit();
        const int around = 200, across = 10;
        int first = room((around + 1) * (across + 1));
        for (int i = 0; i <= around; i++) {
            double ang = 2 * PI * i / around;
            Vec3 d1 = a * std::cos(ang) + b * std::sin(ang);
            for (int j = 0; j <= across; j++) {
                double f = double(j) / across;
                Vec3 d = d1 * (inner + (outer - inner) * f);
                double along = d.dot(away), side = (d - away * along).length();
                double shade = along > 0 ? 0.08 + 0.92 * Surface::smooth(planet * 0.9, planet * 1.08, side) : 1;
                corner(pos + d - eye, f, 0.5, Colour(shade, shade, shade), 0.95);
            }
        }
        grid(first, around, across + 1);
    }

    // The path a body has taken, bright near the body and fading behind it. Drawn as a thin ribbon.
    void trail(const std::deque<Vec3>& path, const Vec3& now, const Colour& c) {
        if (path.size() < 2) return;
        use(glowTexture, ADD, true, false, world);
        int n = int(path.size()) + 1, first = room(2 * n);
        for (int i = 0; i < n; i++) {
            const Vec3& p = i < n - 1 ? path[i] : now;
            Vec3 ahead = (i < n - 1 ? path[std::min(i + 1, n - 2)] : now) - path[std::max(0, i - 1)];
            Vec3 at = p - eye;
            Vec3 side = cross(ahead, at).unit() * (2.1 * scale * perPixel(at));
            double t = double(i) / n, strength = 0.85 * t * t;
            corner(at - side, 0, 0.5, c, strength);
            corner(at + side, 1, 0.5, c, strength);
        }
        grid(first, n - 1, 2);
    }

    // Dotted path shown while you aim.
    void dots(const std::vector<Vec3>& path, const Colour& c) {
        use(glowTexture, ADD, true, false, world);
        for (std::size_t i = 0; i < path.size(); i++) {
            Vec3 at = path[i] - eye;
            spot(at, 4 * scale * perPixel(at), c, 0.9 * (1 - double(i) / path.size()));
        }
    }

    // Text at a screen position; x is the left edge, or the middle when centred.
    void text(double x, double y, const std::string& s, double size, double alpha, bool centred = false) {
        if (s.empty()) return;
        Label l = label(s, int(size * scale));
        if (centred) x -= l.w / 2.0;
        x = std::floor(x); y = std::floor(y);
        use(l.texture, FADE, false, false, page);
        Colour c(0.90, 0.93, 1.0);
        int first = room(4);
        corner(Vec3(x, y, 0), 0, 0, c, alpha);
        corner(Vec3(x, y + l.h, 0), 0, 1, c, alpha);
        corner(Vec3(x + l.w, y, 0), 1, 0, c, alpha);
        corner(Vec3(x + l.w, y + l.h, 0), 1, 1, c, alpha);
        grid(first, 1, 2);
    }

    // Same name, different parameters: text that hangs under a ball in the 3D world.
    void text(const Vec3& pos, double radius, const std::string& s, double size, double alpha) {
        double x, y;
        if (toScreen(pos, x, y)) text(x, y + pixels(pos, radius) + 5 * scale, s, size, alpha, true);
    }

    bool toScreen(const Vec3& p, double& x, double& y) const {
        Vec3 d = p - eye;
        double ahead = -back.dot(d);
        if (ahead < 0.2) return false;
        x = width / 2.0 + right.dot(d) / ahead * ZOOM * height / 2;
        y = height / 2.0 - up.dot(d) / ahead * ZOOM * height / 2;
        return true;
    }
    double pixels(const Vec3& pos, double radius) const {   // how big a ball looks on screen
        return radius / perPixel(pos - eye);
    }
    // The point of the orbit plane under the mouse.
    bool toPlane(double mx, double my, double planeY, Vec3& out) const {
        Vec3 d = right * ((mx - width / 2.0) / (ZOOM * height / 2)) + up * ((height / 2.0 - my) / (ZOOM * height / 2)) - back;
        if (std::fabs(d.y) < 1e-9) return false;
        double t = (planeY - eye.y) / d.y;
        if (t < 0 || t > 1500) return false;
        out = eye + d * t;
        return true;
    }

    static const std::vector<std::string>& styles() {
        static const std::vector<std::string> all = {"sun", "mercury", "venus", "earth", "moon", "mars", "jupiter", "saturn",
                                                     "uranus", "neptune", "coral", "teal", "violet", "lava", "jade"};
        return all;
    }
    static bool knows(const std::string& style) { return std::count(styles().begin(), styles().end(), style) > 0; }
    static Colour styleColour(const std::string& s) {        // trail and air colour
        static const std::map<std::string, Colour> c = {
            {"mercury", Colour(0.72, 0.62, 0.54)}, {"venus", Colour(0.98, 0.78, 0.45)}, {"earth", Colour(0.35, 0.62, 1.0)},
            {"mars", Colour(0.95, 0.42, 0.22)}, {"jupiter", Colour(0.90, 0.66, 0.46)}, {"saturn", Colour(0.95, 0.80, 0.50)},
            {"uranus", Colour(0.50, 0.88, 0.92)}, {"neptune", Colour(0.28, 0.45, 1.0)}, {"coral", Colour(1.0, 0.48, 0.45)},
            {"teal", Colour(0.25, 0.85, 0.75)}, {"violet", Colour(0.66, 0.46, 1.0)}, {"lava", Colour(1.0, 0.42, 0.12)},
            {"jade", Colour(0.45, 0.85, 0.50)}};
        auto it = c.find(s);
        return it == c.end() ? Colour(0.8, 0.8, 0.8) : it->second;
    }

    // Surface picture for a style, wrapped once around a ball. Row 0 is the south pole.
    static Picture paint(const std::string& style) {
        if (style == "sky") return paintSky();
        Picture p = blank(1024, 512);
        for (int y = 0; y < p.h; y++)
            for (int x = 0; x < p.w; x++) put(p, x, y, Surface::colour(style, direction(double(x) / (p.w - 1), double(y) / (p.h - 1))), 1);
        return p;
    }

private:
    static constexpr double PI = 3.14159265358979;
    static constexpr double ZOOM = 2.6050890646938;          // 1 / tan(21 degrees): a 42 degree view
    struct Dot { Vec3 dir; Colour colour; double size; };
    struct Label { int texture, w, h; };
    struct Ball { int around, rows; std::vector<Vec3> dirs; std::vector<float> u, v; };

    Screen& screen;
    Batch batch;
    std::map<std::string, int> textures;
    std::map<std::string, Label> labels;
    std::vector<Dot> stars;
    Ball fine, coarse;
    int glowTexture = 0, ringTexture = 0;
    int width = 1, height = 1;
    double scale = 1;
    Vec3 eye, right, up, back, light;
    float world[16], page[16];

    // ---------------- collecting triangles ----------------
    // Triangles with the same picture and settings are sent together, which is much faster.
    void use(int texture, Blend blend, bool depthTest, bool depthWrite, const float* matrix) {
        if (batch.texture != texture || batch.blend != blend || batch.depthTest != depthTest || batch.depthWrite != depthWrite) flush();
        batch.texture = texture;
        batch.blend = blend;
        batch.depthTest = depthTest;
        batch.depthWrite = depthWrite;
        std::copy(matrix, matrix + 16, batch.matrix);
    }
    void flush() {
        if (!batch.corners.empty()) screen.draw(batch);
        batch.vertices.clear();
        batch.corners.clear();
    }
    int room(int count) {                                    // corner numbers must stay below 65536
        if (batch.vertices.size() + count > 65000) flush();
        return int(batch.vertices.size());
    }
    void corner(const Vec3& p, double u, double v, const Colour& c, double a) {
        batch.vertices.push_back(Vertex{float(p.x), float(p.y), float(p.z), float(u), float(v), toByte(c.x), toByte(c.y), toByte(c.z), toByte(a)});
    }
    void grid(int first, int strips, int perRow) {           // joins rows of corners with triangles
        for (int i = 0; i < strips; i++)
            for (int j = 0; j + 1 < perRow; j++) {
                int a = first + i * perRow + j, b = a + perRow;
                for (int k : {a, a + 1, b, b, a + 1, b + 1}) batch.corners.push_back(static_cast<unsigned short>(k));
            }
    }
    void spot(const Vec3& at, double size, const Colour& c, double strength) {
        Vec3 r = right * size, u = up * size;
        int first = room(4);
        corner(at - r - u, 0, 0, c, strength);
        corner(at - r + u, 0, 1, c, strength);
        corner(at + r - u, 1, 0, c, strength);
        corner(at + r + u, 1, 1, c, strength);
        grid(first, 1, 2);
    }
    double perPixel(const Vec3& fromEye) const { return std::max(0.1, fromEye.length()) * 2 / (ZOOM * height); }
    static Vec3 cross(const Vec3& a, const Vec3& b) { return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }

    static Ball makeBall(int around, int rows) {
        Ball b;
        b.around = around; b.rows = rows;
        for (int i = 0; i <= around; i++)
            for (int j = 0; j <= rows; j++) {
                b.u.push_back(float(i) / around);
                b.v.push_back(float(j) / rows);
                b.dirs.push_back(direction(double(i) / around, double(j) / rows));
            }
        return b;
    }

    void drawBall(const Ball& ball, const Vec3& centre, double radius, double spin, double tilt, bool lit) {
        double s = std::sin(spin * PI / 180), c = std::cos(spin * PI / 180), ts = std::sin(-tilt * PI / 180), tc = std::cos(-tilt * PI / 180);
        Vec3 sun = light - eye;
        int first = room(int(ball.dirs.size()));
        for (std::size_t i = 0; i < ball.dirs.size(); i++) {
            const Vec3& d = ball.dirs[i];
            double x = d.x * c + d.z * s, z = d.z * c - d.x * s;          // spin around the axis
            Vec3 n(x * tc - d.y * ts, x * ts + d.y * tc, z);              // lean the axis
            Vec3 p = centre + n * radius;
            Colour shade(1, 1, 1);
            if (lit) {                                                    // brighter where it faces the Sun
                double facing = std::max(0.0, n.dot((sun - p).unit()));
                shade = Colour(0.13, 0.14, 0.18) + Colour(1.12, 1.08, 1.0) * facing;
            }
            corner(p, ball.u[i], ball.v[i], shade, 1);
        }
        grid(first, ball.around, ball.rows + 1);
    }

    void drawSky() {
        use(textures["sky"], SOLID, false, false, world);
        drawBall(coarse, Vec3(), 100, 0, 0, false);
        use(glowTexture, ADD, false, false, world);
        for (const Dot& s : stars) {
            Vec3 at = s.dir * 90;
            spot(at, s.size * scale * perPixel(at), s.colour, 1);
        }
    }

    // ---------------- painting pictures ----------------
    static unsigned char toByte(double v) { return static_cast<unsigned char>(255 * std::max(0.0, std::min(1.0, v)) + 0.5); }
    static Picture blank(int w, int h) {
        Picture p;
        p.w = w; p.h = h;
        p.rgba.assign(std::size_t(w) * h * 4, 255);
        return p;
    }
    static void put(Picture& p, int x, int y, const Colour& c, double a) {
        unsigned char* px = &p.rgba[4 * (std::size_t(y) * p.w + x)];
        px[0] = toByte(c.x); px[1] = toByte(c.y); px[2] = toByte(c.z); px[3] = toByte(a);
    }
    static Vec3 direction(double u, double v) {   // place on a ball for a place in its picture
        double a = 2 * PI * u, lat = PI * (v - 0.5);
        return Vec3(std::cos(lat) * std::cos(a), std::sin(lat), std::cos(lat) * std::sin(a));
    }

    static Picture paintSky() {   // a faint milky way
        Picture p = blank(1024, 512);
        std::mt19937 rng(3);
        for (int y = 0; y < p.h; y++)
            for (int x = 0; x < p.w; x++) {
                Vec3 d = direction(double(x) / (p.w - 1), double(y) / (p.h - 1));
                double n = Noise::layers(d, 2.4, 6);
                double off = d.dot(Vec3(0.45, 0.62, 0.64)) + 0.10 * n;
                double band = std::exp(-off * off * 14), dust = Surface::smooth(0.05, 0.5, Noise::layers(d + Vec3(5, 1, 2), 4, 6));
                double glow = std::max(0.0, band * (0.55 + 0.6 * n) * (1 - 0.75 * dust));
                double grain = (rng() % 1000 / 1000.0 - 0.5) / 255;   // hides colour steps in dark areas
                Colour c = Surface::mix(Colour(0.10, 0.10, 0.17), Colour(0.17, 0.11, 0.12), Surface::smooth(-0.3, 0.5, n)) * glow;
                put(p, x, y, c + Colour(0.012 + grain, 0.014 + grain, 0.028 + grain), 1);
            }
        return p;
    }

    static Picture paintGlow() {
        Picture p = blank(256, 256);
        std::mt19937 rng(5);
        for (int y = 0; y < p.h; y++)
            for (int x = 0; x < p.w; x++) {
                double dx = (x + 0.5) / p.w * 2 - 1, dy = (y + 0.5) / p.h * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
                double v = r < 1 ? (1 - r) * (1 - r) * (1 + 2 * r) * (1 - 0.35 * r) : 0;
                put(p, x, y, Colour(1, 1, 1), v > 0 ? v + (rng() % 1000 / 1000.0 - 0.5) / 255 : 0);
            }
        return p;
    }

    static Picture paintRing() {
        Picture p = blank(512, 4);
        for (int x = 0; x < p.w; x++) {
            double t = double(x) / p.w;
            double a = 0.75 + 0.35 * Noise::layers(Vec3(t * 14, 0.3, 0.7), 1, 5);
            a *= Surface::smooth(0.0, 0.10, t) * (1 - Surface::smooth(0.95, 1.0, t));
            a *= 1 - 0.95 * Surface::smooth(0.62, 0.64, t) * (1 - Surface::smooth(0.69, 0.71, t));   // the dark gap
            a *= 0.45 + 0.55 * Surface::smooth(0.22, 0.27, t);
            double mixing = 0.5 + Noise::layers(Vec3(t * 9, 4.4, 2.2), 1, 4);
            for (int y = 0; y < p.h; y++) put(p, x, y, Surface::mix(Colour(0.70, 0.58, 0.42), Colour(0.97, 0.88, 0.70), mixing), a);
        }
        return p;
    }

    // Each piece of text becomes a small picture once, and is reused after that.
    Label label(const std::string& s, int size) {
        std::string key = std::to_string(size) + s;
        auto found = labels.find(key);
        if (found != labels.end()) return found->second;
        if (labels.size() > 200) {
            flush();
            for (auto& l : labels) screen.removeTexture(l.second.texture);
            labels.clear();
        }
        Picture p = screen.letters(s, size);
        Label l = {screen.addTexture(p, false), p.w, p.h};
        labels[key] = l;
        return l;
    }
};
