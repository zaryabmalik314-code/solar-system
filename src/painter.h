// painter.h - the only file that draws with OpenGL. Bodies just say "sphere here, glow there".
// OOP topics: encapsulation (all OpenGL details are private), static members, overloading (text).
#pragma once

#include <windows.h>
#include <GL/gl.h>
#include <GL/glu.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "surfaces.h"
#include "vec3.h"

struct View {                 // where the camera is
    Vec3 target;
    double distance = 50, yaw = 25, pitch = 30;   // angles in degrees
};

class Painter {
public:
    // Call once, after the window has an OpenGL context.
    void setup() {
        // Paint every surface at the same time, one thread each, then hand them to OpenGL.
        std::vector<std::vector<unsigned char>> pictures(styles().size());
        std::vector<std::thread> workers;
        for (std::size_t i = 0; i < pictures.size(); i++)
            workers.emplace_back([&pictures, i] { pictures[i] = paintSurface(styles()[i]); });
        for (std::thread& t : workers) t.join();
        for (std::size_t i = 0; i < pictures.size(); i++) textures[styles()[i]] = upload(SURFACE_W, SURFACE_H, pictures[i]);
        glowTexture = paintGlow();
        ringTexture = paintRing();
        skyTexture = paintSky();
        ball = glGenLists(1);
        GLUquadric* q = gluNewQuadric();
        gluQuadricTexture(q, GL_TRUE);
        glNewList(ball, GL_COMPILE);
        gluSphere(q, 1, 72, 48);
        glEndList();
        gluDeleteQuadric(q);
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> unit(0, 1);
        for (int i = 0; i < 2600; i++) {
            double y = 2 * unit(rng) - 1, a = 2 * PI * unit(rng), r = std::sqrt(1 - y * y), b = std::pow(unit(rng), 5);
            Colour tint = Surface::mix(Colour(1, 0.82, 0.66), Colour(0.72, 0.84, 1), unit(rng));
            stars.push_back(Dot{Vec3(r * std::cos(a), y, r * std::sin(a)), tint * (0.35 + 0.65 * b), 1.0 + 2.2 * b});
        }
    }

    void begin(int w, int h, double dpiScale, const View& view, const Vec3& sun) {
        width = w; height = h; scale = dpiScale; light = sun;
        glViewport(0, 0, w, h);
        glDepthMask(GL_TRUE);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluPerspective(42, double(w) / h, 0.2, 2000);
        double yaw = view.yaw * PI / 180, pitch = view.pitch * PI / 180;
        Vec3 back(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
        eye = view.target + back * view.distance;
        right = Vec3(std::cos(yaw), 0, -std::sin(yaw));
        up = Vec3(back.y * right.z - back.z * right.y, back.z * right.x - back.x * right.z, back.x * right.y - back.y * right.x);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        gluLookAt(eye.x, eye.y, eye.z, view.target.x, view.target.y, view.target.z, 0, 1, 0);
        glGetDoublev(GL_MODELVIEW_MATRIX, modelview);
        glGetDoublev(GL_PROJECTION_MATRIX, projection);

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_NORMALIZE);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_LINE_SMOOTH);
        glTexEnvi(POINT_SPRITE, 0x8862, GL_TRUE);    // stretch the glow picture over each point
        GLfloat at[] = {GLfloat(sun.x), GLfloat(sun.y), GLfloat(sun.z), 1};
        GLfloat bright[] = {1.12f, 1.08f, 1.0f, 1}, dark[] = {0.13f, 0.14f, 0.18f, 1};
        glLightfv(GL_LIGHT0, GL_POSITION, at);       // the Sun lights every planet
        glLightfv(GL_LIGHT0, GL_DIFFUSE, bright);
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, dark);
        glEnable(GL_LIGHT0);
        drawSky();
    }

    void sphere(const Vec3& pos, double radius, const std::string& style, double spin, double tilt, bool lit) {
        glBindTexture(GL_TEXTURE_2D, textures[style]);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        if (lit) glEnable(GL_LIGHTING); else glDisable(GL_LIGHTING);
        glColor3f(1, 1, 1);
        GLfloat white[] = {1, 1, 1, 1};
        glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, white);
        glPushMatrix();
        glTranslated(pos.x, pos.y, pos.z);
        glRotated(-tilt, 0, 0, 1);
        glRotated(-90, 1, 0, 0);
        glRotated(spin, 0, 0, 1);
        glScaled(radius, radius, radius);
        glCallList(ball);
        glPopMatrix();
        glDisable(GL_LIGHTING);
    }

    // A soft round light that always faces the camera and adds to what is behind it.
    void glow(const Vec3& pos, double size, const Colour& c, double strength) {
        additive();
        glBindTexture(GL_TEXTURE_2D, glowTexture);
        glColor4d(c.x, c.y, c.z, strength);
        Vec3 r = right * size, u = up * size;
        glBegin(GL_QUADS);
        corner(pos - r - u, 0, 0); corner(pos + r - u, 1, 0); corner(pos + r + u, 1, 1); corner(pos - r + u, 0, 1);
        glEnd();
    }

    // Flat ring with the planet's own shadow falling across it.
    void ring(const Vec3& pos, double planet, double inner, double outer, double tilt) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glBindTexture(GL_TEXTURE_2D, ringTexture);
        double t = -tilt * PI / 180;
        Vec3 a(std::cos(t), std::sin(t), 0), b(0, 0, 1), away = (pos - light).unit();
        const int around = 240, across = 10;
        for (int j = 0; j < across; j++) {
            glBegin(GL_TRIANGLE_STRIP);
            for (int i = 0; i <= around; i++) {
                double ang = 2 * PI * i / around;
                for (int k = 0; k < 2; k++) {
                    double f = double(j + k) / across;
                    Vec3 d = (a * std::cos(ang) + b * std::sin(ang)) * (inner + (outer - inner) * f);
                    double along = d.dot(away), side = (d - away * along).length();
                    double shade = along > 0 ? 0.08 + 0.92 * Surface::smooth(planet * 0.9, planet * 1.08, side) : 1;
                    glColor4d(shade, shade, shade, 0.95);
                    corner(pos + d, f, 0.5);
                }
            }
            glEnd();
        }
    }

    // The path a body has taken, bright near the body and fading behind it.
    void trail(const std::deque<Vec3>& path, const Vec3& now, const Colour& c) {
        if (path.size() < 2) return;
        additive();
        glBindTexture(GL_TEXTURE_2D, 0);
        glLineWidth(GLfloat(1.5 * scale));
        glBegin(GL_LINE_STRIP);
        for (std::size_t i = 0; i < path.size(); i++) {
            double t = double(i) / path.size();
            glColor4d(c.x, c.y, c.z, 0.55 * t * t);
            glVertex3d(path[i].x, path[i].y, path[i].z);
        }
        glColor4d(c.x, c.y, c.z, 0.55);
        glVertex3d(now.x, now.y, now.z);
        glEnd();
    }

    // Dotted path shown while you aim.
    void dots(const std::vector<Vec3>& path, const Colour& c) {
        additive();
        glBindTexture(GL_TEXTURE_2D, glowTexture);
        glEnable(POINT_SPRITE);
        glPointSize(GLfloat(8 * scale));
        glBegin(GL_POINTS);
        for (std::size_t i = 0; i < path.size(); i++) {
            glColor4d(c.x, c.y, c.z, 0.9 * (1 - double(i) / path.size()));
            glVertex3d(path[i].x, path[i].y, path[i].z);
        }
        glEnd();
        glDisable(POINT_SPRITE);
    }

    // Text at a screen position; x is the left edge, or the middle when centred.
    void text(double x, double y, const std::string& s, double size, double alpha, bool centred = false) {
        if (s.empty()) return;
        Label l = label(s, int(size * scale));
        if (centred) x -= l.w / 2.0;
        x = std::floor(x); y = std::floor(y);
        glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0, width, height, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, l.texture);
        glColor4d(0.90, 0.93, 1.0, alpha);
        glBegin(GL_QUADS);
        glTexCoord2d(0, 0); glVertex2d(x, y);
        glTexCoord2d(1, 0); glVertex2d(x + l.w, y);
        glTexCoord2d(1, 1); glVertex2d(x + l.w, y + l.h);
        glTexCoord2d(0, 1); glVertex2d(x, y + l.h);
        glEnd();
        glEnable(GL_DEPTH_TEST);
        glMatrixMode(GL_PROJECTION); glPopMatrix();
        glMatrixMode(GL_MODELVIEW); glPopMatrix();
    }

    // Same name, different parameters: text that hangs under a ball in the 3D world.
    void text(const Vec3& pos, double radius, const std::string& s, double size, double alpha) {
        double x, y;
        if (toScreen(pos, x, y)) text(x, y + pixels(pos, radius) + 5 * scale, s, size, alpha, true);
    }

    bool toScreen(const Vec3& p, double& x, double& y) const {
        GLint port[4] = {0, 0, width, height};
        double z;
        gluProject(p.x, p.y, p.z, modelview, projection, port, &x, &y, &z);
        y = height - y;
        return z < 1;
    }
    double pixels(const Vec3& pos, double radius) const {   // how big a ball looks on screen
        return radius / std::max(0.1, (pos - eye).length()) * height / (2 * std::tan(21 * PI / 180));
    }
    // The point of the orbit plane under the mouse.
    bool toPlane(double mx, double my, double planeY, Vec3& out) const {
        GLint port[4] = {0, 0, width, height};
        Vec3 distant;
        gluUnProject(mx, height - my, 1, modelview, projection, port, &distant.x, &distant.y, &distant.z);
        Vec3 d = distant - eye;
        if (std::fabs(d.y) < 1e-9) return false;
        double t = (planeY - eye.y) / d.y;
        if (t < 0 || t > 1) return false;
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

private:
    static constexpr double PI = 3.14159265358979;
    static const GLenum POINT_SPRITE = 0x8861;
    struct Dot { Vec3 dir; Colour colour; double size; };
    struct Label { GLuint texture; int w, h; };

    std::map<std::string, GLuint> textures;
    std::map<std::string, Label> labels;
    std::vector<Dot> stars;
    GLuint glowTexture = 0, ringTexture = 0, skyTexture = 0, ball = 0;
    int width = 1, height = 1;
    double scale = 1;
    Vec3 eye, right, up, light;
    double modelview[16], projection[16];

    static void corner(const Vec3& p, double u, double v) { glTexCoord2d(u, v); glVertex3d(p.x, p.y, p.z); }
    static void additive() {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
    }

    void drawSky() {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glPushMatrix();
        glTranslated(eye.x, eye.y, eye.z);
        glBindTexture(GL_TEXTURE_2D, skyTexture);
        glColor3f(1, 1, 1);
        glPushMatrix();
        glScaled(100, 100, 100);
        glCallList(ball);
        glPopMatrix();
        additive();
        glBindTexture(GL_TEXTURE_2D, glowTexture);
        glEnable(POINT_SPRITE);
        for (const Dot& s : stars) {
            glPointSize(GLfloat(s.size * 2.6 * scale));
            glBegin(GL_POINTS);
            glColor4d(s.colour.x, s.colour.y, s.colour.z, 1);
            glVertex3d(s.dir.x * 90, s.dir.y * 90, s.dir.z * 90);
            glEnd();
        }
        glDisable(POINT_SPRITE);
        glPopMatrix();
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    }

    static unsigned char toByte(double v) { return static_cast<unsigned char>(255 * std::max(0.0, std::min(1.0, v)) + 0.5); }

    static GLuint upload(int w, int h, const std::vector<unsigned char>& rgba) {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);   // clamp to edge
        gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        return t;
    }

    // Direction on the ball for pixel (x, y) of a wrapped-around picture; y up is north.
    static Vec3 direction(int x, int y, int w, int h) {
        double a = 2 * PI * x / (w - 1), lat = PI * (double(y) / (h - 1) - 0.5);
        return Vec3(std::cos(lat) * std::cos(a), std::sin(lat), std::cos(lat) * std::sin(a));
    }

    static const int SURFACE_W = 1024, SURFACE_H = 512;
    static std::vector<unsigned char> paintSurface(const std::string& style) {
        const int w = SURFACE_W, h = SURFACE_H;
        std::vector<unsigned char> px(w * h * 4, 255);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                Colour c = Surface::colour(style, direction(x, y, w, h));
                unsigned char* p = &px[4 * (y * w + x)];
                p[0] = toByte(c.x); p[1] = toByte(c.y); p[2] = toByte(c.z);
            }
        return px;
    }

    static GLuint paintSky() {   // a faint milky way
        const int w = 1024, h = 512;
        std::vector<unsigned char> px(w * h * 4, 255);
        std::mt19937 rng(3);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                Vec3 d = direction(x, y, w, h);
                double n = Noise::layers(d, 2.4, 6);
                double off = d.dot(Vec3(0.45, 0.62, 0.64)) + 0.10 * n;
                double band = std::exp(-off * off * 14), dust = Surface::smooth(0.05, 0.5, Noise::layers(d + Vec3(5, 1, 2), 4, 6));
                double glow = std::max(0.0, band * (0.55 + 0.6 * n) * (1 - 0.75 * dust));
                Colour c = Surface::mix(Colour(0.10, 0.10, 0.17), Colour(0.17, 0.11, 0.12), Surface::smooth(-0.3, 0.5, n)) * glow;
                c += Colour(0.012, 0.014, 0.028);
                double grain = (rng() % 1000 / 1000.0 - 0.5) / 255;   // hides colour steps in dark areas
                unsigned char* p = &px[4 * (y * w + x)];
                p[0] = toByte(c.x + grain); p[1] = toByte(c.y + grain); p[2] = toByte(c.z + grain);
            }
        return upload(w, h, px);
    }

    static GLuint paintGlow() {
        const int n = 256;
        std::vector<unsigned char> px(n * n * 4, 255);
        std::mt19937 rng(5);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                double dx = (x + 0.5) / n * 2 - 1, dy = (y + 0.5) / n * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
                double v = r < 1 ? (1 - r) * (1 - r) * (1 + 2 * r) * (1 - 0.35 * r) : 0;
                px[4 * (y * n + x) + 3] = v > 0 ? toByte(v + (rng() % 1000 / 1000.0 - 0.5) / 255) : 0;
            }
        return upload(n, n, px);
    }

    static GLuint paintRing() {
        const int w = 512, h = 4;
        std::vector<unsigned char> px(w * h * 4);
        for (int x = 0; x < w; x++) {
            double t = double(x) / w;
            double a = 0.75 + 0.35 * Noise::layers(Vec3(t * 14, 0.3, 0.7), 1, 5);
            a *= Surface::smooth(0.0, 0.10, t) * (1 - Surface::smooth(0.95, 1.0, t));
            a *= 1 - 0.95 * Surface::smooth(0.62, 0.64, t) * (1 - Surface::smooth(0.69, 0.71, t));   // the dark gap
            a *= 0.45 + 0.55 * Surface::smooth(0.22, 0.27, t);
            double mixing = 0.5 + Noise::layers(Vec3(t * 9, 4.4, 2.2), 1, 4);
            Colour c = Surface::mix(Colour(0.70, 0.58, 0.42), Colour(0.97, 0.88, 0.70), mixing);
            for (int y = 0; y < h; y++) {
                unsigned char* p = &px[4 * (y * w + x)];
                p[0] = toByte(c.x); p[1] = toByte(c.y); p[2] = toByte(c.z); p[3] = toByte(a);
            }
        }
        return upload(w, h, px);
    }

    // Windows draws the letters once into a picture; after that it is just a texture.
    Label label(const std::string& s, int size) {
        std::string key = std::to_string(size) + s;
        auto found = labels.find(key);
        if (found != labels.end()) return found->second;
        if (labels.size() > 200) {
            for (auto& l : labels) glDeleteTextures(1, &l.second.texture);
            labels.clear();
        }
        HDC dc = CreateCompatibleDC(nullptr);
        HFONT font = CreateFontA(-size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI");
        HGDIOBJ oldFont = SelectObject(dc, font);
        SIZE box;
        GetTextExtentPoint32A(dc, s.c_str(), int(s.size()), &box);
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = box.cx;
        info.bmiHeader.biHeight = -box.cy;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ oldBmp = SelectObject(dc, bmp);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkColor(dc, RGB(0, 0, 0));
        TextOutA(dc, 0, 0, s.c_str(), int(s.size()));
        GdiFlush();
        std::vector<unsigned char> px(box.cx * box.cy * 4, 255);
        for (int i = 0; i < box.cx * box.cy; i++) px[4 * i + 3] = static_cast<unsigned char*>(bits)[4 * i + 1];
        Label l;
        l.w = box.cx; l.h = box.cy;
        glGenTextures(1, &l.texture);
        glBindTexture(GL_TEXTURE_2D, l.texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, l.w, l.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        SelectObject(dc, oldBmp); SelectObject(dc, oldFont);
        DeleteObject(bmp); DeleteObject(font); DeleteDC(dc);
        labels[key] = l;
        return l;
    }
};
