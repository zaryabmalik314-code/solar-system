// Solar System - throw planets into a solar system that runs on real gravity.
// This file: the window, the mouse and the keyboard.
#include "painter.h"
#include "body.h"
#include "universe.h"

#include <cstdlib>

typedef BOOL(WINAPI* ChooseFormat)(HDC, const int*, const float*, UINT, int*, UINT*);
typedef BOOL(WINAPI* SwapInterval)(int);

class App {
public:
    int run(int argc, char** argv) {
        self = this;
        SetProcessDPIAware();
        if (!openWindow()) {
            MessageBoxA(nullptr, "Could not start OpenGL on this computer.", "Solar System", MB_ICONERROR);
            return 1;
        }
        painter.setup();
        if (!restart("systems/solar.txt")) return 1;
        if (argc > 2 && std::string(argv[1]) == "--shot") return screenshot(argc, argv);

        ShowWindow(window, SW_SHOWMAXIMIZED);
        LARGE_INTEGER rate, last, now;
        QueryPerformanceFrequency(&rate);
        QueryPerformanceCounter(&last);
        double waiting = 0;
        for (;;) {
            MSG msg;
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) return 0;
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            QueryPerformanceCounter(&now);
            double dt = std::min(0.05, double(now.QuadPart - last.QuadPart) / rate.QuadPart);
            last = now;
            messageTime -= dt;
            if (!paused) waiting += dt * speed;
            while (waiting >= Universe::STEP) { universe.step(); waiting -= Universe::STEP; }
            follow(dt);
            draw();
            SwapBuffers(dc);
            if (IsIconic(window)) Sleep(30);
        }
    }

private:
    inline static App* self = nullptr;
    HWND window = nullptr;
    HDC dc = nullptr;
    Painter painter;
    Universe universe;
    View view;
    int width = 1280, height = 720;
    double scale = 1, speed = 1;
    bool paused = false, names = true;
    int focus = 0;                 // id of the body the camera follows, 0 = the Sun
    static constexpr double HOME = 58;   // camera distance that shows the whole system
    double wantedDistance = HOME;
    int kind = 1, thrown = 0;      // what the next throw makes: 1 rock, 2 giant, 3 comet
    std::string message;
    double messageTime = 0;
    bool turning = false;          // camera is swinging to a planet's sunny side
    double lastAngle = 0;

    bool leftDown = false, rightDown = false;
    POINT pressed = {0, 0}, mouse = {0, 0};

    // ---------------- things the user can do ----------------
    void say(const std::string& s) { message = s; messageTime = 2.5; }

    bool restart(const std::string& file) {
        std::string error;
        if (!universe.load(file, error)) {
            MessageBoxA(window, error.c_str(), "Solar System", MB_ICONERROR);
            return false;
        }
        for (int i = 0; i < 240 * 45; i++) universe.step();   // run ahead so the trails are already there
        focus = 0;
        wantedDistance = HOME;
        return true;
    }

    Vec3 sunPos() const {
        for (const Body* b : universe.all()) if (!b->canBeSwallowed()) return b->getPos();
        return Vec3();
    }

    bool aim(Vec3& from, Vec3& velocity) const {   // drag = direction and speed
        Vec3 to;
        double y = sunPos().y;
        if (!painter.toPlane(pressed.x, pressed.y, y, from) || !painter.toPlane(mouse.x, mouse.y, y, to)) return false;
        velocity = (to - from) * 0.9;
        double v = velocity.length();
        if (v > 25) velocity = velocity * (25 / v);
        return true;
    }
    bool dragging() const { return leftDown && std::abs(mouse.x - pressed.x) + std::abs(mouse.y - pressed.y) > 10 * scale; }

    void throwBody() {
        Vec3 from, vel;
        if (!aim(from, vel)) return;
        static const char* rocks[] = {"jade", "lava", "venus", "earth"};
        static const char* giants[] = {"violet", "coral", "teal"};
        std::string name = "New" + std::to_string(++thrown);
        // "new" makes different types here, but the universe stores them all as Body*
        if (kind == 1) universe.add(new Planet(name, rocks[(thrown - 1) % 4], 0.5, 0.02, from, vel, 15, false));
        if (kind == 2) universe.add(new Planet(name, giants[(thrown - 1) % 3], 1.2, 4, from, vel, 20, thrown % 2 == 1));
        if (kind == 3) universe.add(new Comet(name, 0.14, 0.0001, from, vel));
    }

    void clickAt(double x, double y) {            // follow the body under the mouse
        const Body* best = nullptr;
        double bestGap = 14 * scale;
        for (const Body* b : universe.all()) {
            double bx, by;
            if (!painter.toScreen(b->getPos(), bx, by)) continue;
            double gap = std::hypot(bx - x, by - y) - painter.pixels(b->getPos(), b->getRadius());
            if (gap < bestGap) { bestGap = gap; best = b; }
        }
        if (best) lookAt(best);
    }
    void lookAt(const Body* b) {
        focus = b->canBeSwallowed() ? b->getId() : 0;
        turning = focus != 0;
        wantedDistance = focus ? std::max(1.6, b->getRadius() * 7) : HOME;
    }

    void follow(double dt) {
        const Body* b = universe.find(focus);
        if (!b && focus) { focus = 0; wantedDistance = HOME; }
        Vec3 target = b ? b->getPos() : sunPos();
        double ease = 1 - std::exp(-6 * dt);
        if (b) {
            // Swing round to the sunny side, then keep turning with the planet so it stays lit.
            Vec3 d = sunPos() - target;
            double angle = std::atan2(d.x, d.z) * 180 / 3.14159265358979;
            if (turning) {
                double gap = std::remainder(angle + 48 - view.yaw, 360.0);
                view.yaw += gap * ease;
                view.pitch += (14 - view.pitch) * ease;
                if (std::fabs(gap) < 0.5) turning = false;
            } else view.yaw += std::remainder(angle - lastAngle, 360.0);
            lastAngle = angle;
        }
        if (b && !paused) view.target += b->getVel() * (dt * speed);   // keep up with a moving planet
        view.target += (target - view.target) * ease;
        view.distance *= std::pow(wantedDistance / view.distance, ease);
    }

    void key(int k) {
        if (k == VK_SPACE) paused = !paused;
        if (k >= '1' && k <= '3') kind = k - '0';
        if (k == 'N') names = !names;
        if (k == VK_UP) speed = std::min(8.0, speed * 2);
        if (k == VK_DOWN) speed = std::max(0.125, speed / 2);
        if (k == 'S') say(universe.save("systems/saved.txt") ? "Saved" : "Could not save");
        if (k == 'L') {
            if (GetFileAttributesA("systems/saved.txt") == INVALID_FILE_ATTRIBUTES) say("Nothing saved yet. Press S first.");
            else if (restart("systems/saved.txt")) say("Loaded");
        }
        if (k == 'R') restart("systems/solar.txt");
        if (k == VK_ESCAPE) {
            if (focus) { focus = 0; wantedDistance = HOME; }
            else PostQuitMessage(0);
        }
    }

    // ---------------- drawing ----------------
    void draw() {
        painter.begin(width, height, scale, view, sunPos());
        universe.draw(painter);

        if (names)
            for (const Body* b : universe.all()) {
                bool big = b->canCollide() || painter.pixels(b->getPos(), b->getRadius()) > 8 * scale;
                if (b->canBeSwallowed() && big) painter.text(b->getPos(), b->getRadius(), b->getName(), 13, 0.62);
            }

        double s = scale, bottom = height - 34 * s;
        Vec3 from, vel;
        if (dragging() && aim(from, vel)) {
            std::string verdict;
            painter.dots(universe.predict(from, vel, verdict), Colour(0.6, 0.85, 1));
            painter.glow(from, kind == 2 ? 2.4 : 1.2, Colour(0.6, 0.85, 1), 0.9);
            painter.text(mouse.x + 18 * s, mouse.y - 10 * s, verdict, 16, 0.95);
        }
        static const char* kinds[] = {"", "rocky planet", "gas giant", "comet"};
        painter.text(24 * s, bottom, std::string("Drag to throw a ") + kinds[kind] + "   (1 rocky   2 giant   3 comet)", 15, 0.85);
        painter.text(24 * s, bottom - 24 * s,
                     "Click a planet to visit   Right-drag turn   Scroll zoom   Space pause   Up/Down speed   S save   L load   R restart   Esc back",
                     13, 0.50);

        std::string status;
        if (paused) status = "Paused";
        else if (speed > 1) status = std::to_string(int(speed)) + "x speed";
        else if (speed < 1) status = "1/" + std::to_string(int(1 / speed)) + " speed";
        if (messageTime > 0) status = message;
        painter.text(width / 2.0, 24 * s, status, 18, 0.9, true);
    }

    // Used for testing:
    // SolarSystem --shot file.bmp [seconds] [body] [distance] [pitch] [dragX dragY] [kind] [secondsAfterThrow]
    int screenshot(int argc, char** argv) {
        ShowWindow(window, SW_SHOWNOACTIVATE);
        double seconds = argc > 3 ? std::atof(argv[3]) : 0;
        for (int i = 0; i < int(seconds / Universe::STEP); i++) universe.step();
        if (argc > 4) for (const Body* b : universe.all()) if (b->getName() == argv[4]) lookAt(b);
        if (argc > 5) wantedDistance = std::atof(argv[5]);
        paused = true;
        for (int i = 0; i < 60; i++) follow(0.05);
        if (argc > 6) view.pitch = std::atof(argv[6]);
        paused = false;
        draw();
        if (argc > 8) {                                   // pretend the mouse is dragging
            leftDown = true;
            pressed.x = LONG(width * 0.36); pressed.y = LONG(height * 0.62);
            mouse.x = pressed.x + std::atoi(argv[7]); mouse.y = pressed.y + std::atoi(argv[8]);
        }
        if (argc > 9) kind = std::atoi(argv[9]);
        if (argc > 10) {
            throwBody();
            leftDown = false;
            for (int i = 0; i < int(std::atof(argv[10]) / Universe::STEP); i++) universe.step();
        }
        draw();
        std::vector<unsigned char> px(((width * 3 + 3) & ~3) * height);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, width, height, 0x80E0 /* blue, green, red */, GL_UNSIGNED_BYTE, px.data());
        BITMAPFILEHEADER f = {};
        BITMAPINFOHEADER h = {};
        f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof h; f.bfSize = DWORD(f.bfOffBits + px.size());
        h.biSize = sizeof h; h.biWidth = width; h.biHeight = height; h.biPlanes = 1; h.biBitCount = 24;
        std::ofstream out(argv[2], std::ios::binary);
        out.write(reinterpret_cast<char*>(&f), sizeof f);
        out.write(reinterpret_cast<char*>(&h), sizeof h);
        out.write(reinterpret_cast<char*>(px.data()), px.size());
        return out ? 0 : 1;
    }

    // ---------------- window ----------------
    static LRESULT CALLBACK onMessage(HWND w, UINT m, WPARAM a, LPARAM b) {
        return self && self->window == w ? self->handle(m, a, b) : DefWindowProcA(w, m, a, b);
    }
    LRESULT handle(UINT m, WPARAM a, LPARAM b) {
        POINT at = {short(LOWORD(b)), short(HIWORD(b))};
        switch (m) {
        case WM_SIZE: width = std::max(1, int(LOWORD(b))); height = std::max(1, int(HIWORD(b))); return 0;
        case WM_KEYDOWN: key(int(a)); return 0;
        case WM_LBUTTONDOWN: leftDown = true; pressed = mouse = at; SetCapture(window); return 0;
        case WM_RBUTTONDOWN: rightDown = true; mouse = at; SetCapture(window); return 0;
        case WM_LBUTTONUP:
            if (leftDown) { mouse = at; if (dragging()) throwBody(); else clickAt(at.x, at.y); }
            leftDown = false; ReleaseCapture(); return 0;
        case WM_RBUTTONUP: rightDown = false; ReleaseCapture(); return 0;
        case WM_MOUSEMOVE:
            if (rightDown) {
                turning = false;
                view.yaw -= (at.x - mouse.x) * 0.25 / scale;
                view.pitch = std::max(-85.0, std::min(85.0, view.pitch + (at.y - mouse.y) * 0.25 / scale));
            }
            mouse = at; return 0;
        case WM_MOUSEWHEEL:
            wantedDistance = std::max(0.8, std::min(220.0, wantedDistance * std::pow(0.88, short(HIWORD(a)) / 120.0)));
            return 0;
        case WM_CLOSE: PostQuitMessage(0); return 0;
        }
        return DefWindowProcA(window, m, a, b);
    }

    // Smooth edges need a special pixel format, and Windows only lets us ask for it through
    // OpenGL itself. So: open a tiny hidden window first, ask, then open the real one.
    bool openWindow() {
        WNDCLASSA c = {};
        c.style = CS_OWNDC;
        c.lpfnWndProc = onMessage;
        c.hInstance = GetModuleHandle(nullptr);
        c.hCursor = LoadCursor(nullptr, IDC_ARROW);
        c.lpszClassName = "SolarSystem";
        RegisterClassA(&c);
        PIXELFORMATDESCRIPTOR pfd = {};
        pfd.nSize = sizeof pfd; pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.cColorBits = 32; pfd.cDepthBits = 24;

        HWND test = CreateWindowA("SolarSystem", "", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, c.hInstance, nullptr);
        HDC testDc = GetDC(test);
        SetPixelFormat(testDc, ChoosePixelFormat(testDc, &pfd), &pfd);
        HGLRC testGl = wglCreateContext(testDc);
        wglMakeCurrent(testDc, testGl);
        ChooseFormat choose = reinterpret_cast<ChooseFormat>(reinterpret_cast<void*>(wglGetProcAddress("wglChoosePixelFormatARB")));

        scale = GetDeviceCaps(testDc, LOGPIXELSX) / 96.0;
        RECT r = {0, 0, 1600, 900};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        window = CreateWindowA("SolarSystem", "Solar System", WS_OVERLAPPEDWINDOW, 60, 60, r.right - r.left, r.bottom - r.top,
                               nullptr, nullptr, c.hInstance, nullptr);
        dc = GetDC(window);
        int format = 0;
        UINT count = 0;
        // draw to window, OpenGL, double buffer, 32-bit colour, 24-bit depth, 8 samples per pixel
        const int want[] = {0x2001, 1, 0x2010, 1, 0x2011, 1, 0x2014, 32, 0x2022, 24, 0x2041, 1, 0x2042, 8, 0};
        if (!choose || !choose(dc, want, nullptr, 1, &format, &count) || !count) format = ChoosePixelFormat(dc, &pfd);
        bool ok = SetPixelFormat(dc, format, &pfd);
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(testGl);
        DestroyWindow(test);
        HGLRC gl = wglCreateContext(dc);
        if (!ok || !gl || !wglMakeCurrent(dc, gl)) return false;
        SwapInterval swap = reinterpret_cast<SwapInterval>(reinterpret_cast<void*>(wglGetProcAddress("wglSwapIntervalEXT")));
        if (swap) swap(1);                                // one picture per screen refresh
        return true;
    }
};

int main(int argc, char** argv) {
    // Find the systems folder even when the program is started by double-click.
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string folder(path);
    SetCurrentDirectoryA(folder.substr(0, folder.find_last_of("\\/")).c_str());
    static App app;
    return app.run(argc, argv);
}
