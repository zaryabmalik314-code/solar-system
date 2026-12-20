// main.cpp - the Windows version: a window, the mouse, the keyboard and the speakers.
// OOP topics: WindowsScreen and WindowsSpeaker fill in the abstract classes Screen and Speaker.
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <GL/gl.h>
#include <GL/glu.h>

#include <atomic>
#include <mutex>

#include "game.h"

typedef BOOL(WINAPI* ChooseFormat)(HDC, const int*, const float*, UINT, int*, UINT*);
typedef BOOL(WINAPI* SwapInterval)(int);

// ---------------------------------------------------------------- pictures
class WindowsScreen : public Screen {
public:
    int addTexture(const Picture& p, bool wrap) override {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        const int clampToEdge = 0x812F;
        bool powerOfTwo = (p.w & (p.w - 1)) == 0 && (p.h & (p.h - 1)) == 0;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, powerOfTwo ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap ? GL_REPEAT : clampToEdge);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clampToEdge);
        if (powerOfTwo) gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA8, p.w, p.h, GL_RGBA, GL_UNSIGNED_BYTE, p.rgba.data());
        else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p.w, p.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.rgba.data());
        return int(t);
    }
    void removeTexture(int id) override { GLuint t = id; glDeleteTextures(1, &t); }

    void clear(int width, int height) override {
        glViewport(0, 0, width, height);
        glDepthMask(GL_TRUE);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void draw(const Batch& b) override {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, b.texture);
        if (b.depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        glDepthMask(b.depthWrite);
        if (b.blend == SOLID) glDisable(GL_BLEND); else glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, b.blend == ADD ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(b.matrix);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        const Vertex* v = b.vertices.data();
        glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &v->x);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &v->u);
        glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &v->r);
        glDrawElements(GL_TRIANGLES, GLsizei(b.corners.size()), GL_UNSIGNED_SHORT, b.corners.data());
    }

    Picture letters(const std::string& s, int size) override {   // Windows draws the letters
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
        Picture p;
        p.w = box.cx; p.h = box.cy;
        p.rgba.assign(box.cx * box.cy * 4, 255);
        for (int i = 0; i < box.cx * box.cy; i++) p.rgba[4 * i + 3] = static_cast<unsigned char*>(bits)[4 * i + 1];
        SelectObject(dc, oldBmp); SelectObject(dc, oldFont);
        DeleteObject(bmp); DeleteObject(font); DeleteDC(dc);
        return p;
    }
};

// ---------------------------------------------------------------- sound
// Its own thread mixes everything that is playing and keeps handing small pieces to Windows.
class WindowsSpeaker : public Speaker {
public:
    WindowsSpeaker() {
        WAVEFORMATEX f = {};
        f.wFormatTag = WAVE_FORMAT_PCM;
        f.nChannels = 2;
        f.nSamplesPerSec = Sound::RATE;
        f.wBitsPerSample = 16;
        f.nBlockAlign = 4;
        f.nAvgBytesPerSec = Sound::RATE * 4;
        ready = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        if (waveOutOpen(&out, WAVE_MAPPER, &f, DWORD_PTR(ready), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) out = nullptr;
        if (out) worker = std::thread([this] { run(); });
    }
    ~WindowsSpeaker() override {
        stopping = true;
        SetEvent(ready);
        if (worker.joinable()) worker.join();
        CloseHandle(ready);
    }
    int add(const std::vector<float>& samples, bool repeats) override {
        std::lock_guard<std::mutex> hold(lock);
        clips.push_back(Clip{samples, repeats});
        return int(clips.size()) - 1;
    }
    void play(int sound, double volume, double pitch, double pan) override {
        if (!out) return;
        std::lock_guard<std::mutex> hold(lock);
        if (voices.size() < 40) voices.push_back(Voice{sound, 0, pitch, volume * std::min(1.0, 1 - pan), volume * std::min(1.0, 1 + pan)});
    }
    void mute(bool on) override { muted = on; }

private:
    static const int FRAMES = 600, PIECES = 4;     // 25 thousandths of a second each
    struct Clip { std::vector<float> samples; bool repeats; };
    struct Voice { int clip; double place, pitch, left, right; };
    HWAVEOUT out = nullptr;
    HANDLE ready = nullptr;
    std::thread worker;
    std::mutex lock;
    std::vector<Clip> clips;
    std::vector<Voice> voices;
    std::atomic<bool> stopping{false}, muted{false};
    double level = 0;

    void mix(short* to) {
        std::lock_guard<std::mutex> hold(lock);
        for (int i = 0; i < FRAMES; i++) {
            double l = 0, r = 0;
            for (std::size_t n = 0; n < voices.size();) {
                Voice& v = voices[n];
                const Clip& c = clips[v.clip];
                std::size_t count = c.samples.size() / 2, a = std::size_t(v.place), b = a + 1 < count ? a + 1 : (c.repeats ? 0 : a);
                double t = v.place - a;
                l += v.left * (c.samples[2 * a] * (1 - t) + c.samples[2 * b] * t);
                r += v.right * (c.samples[2 * a + 1] * (1 - t) + c.samples[2 * b + 1] * t);
                v.place += v.pitch;
                if (v.place >= count && c.repeats) v.place -= count;
                if (v.place >= count) voices.erase(voices.begin() + n); else n++;
            }
            level += ((muted ? 0 : 1) - level) * 0.0005;    // fade, so switching never clicks
            to[2 * i] = short(32000 * std::tanh(l * level));
            to[2 * i + 1] = short(32000 * std::tanh(r * level));
        }
    }
    void run() {
        std::vector<short> data[PIECES];
        WAVEHDR head[PIECES] = {};
        for (int i = 0; i < PIECES; i++) {
            data[i].assign(2 * FRAMES, 0);
            head[i].lpData = reinterpret_cast<char*>(data[i].data());
            head[i].dwBufferLength = 4 * FRAMES;
            waveOutPrepareHeader(out, &head[i], sizeof(WAVEHDR));
            waveOutWrite(out, &head[i], sizeof(WAVEHDR));
        }
        while (!stopping) {
            WaitForSingleObject(ready, 200);
            for (int i = 0; i < PIECES; i++)
                if (head[i].dwFlags & WHDR_DONE) {
                    mix(data[i].data());
                    waveOutWrite(out, &head[i], sizeof(WAVEHDR));
                }
        }
        waveOutReset(out);
        for (WAVEHDR& h : head) waveOutUnprepareHeader(out, &h, sizeof(WAVEHDR));
        waveOutClose(out);
    }
};

// ---------------------------------------------------------------- window
class App {
public:
    int run(int argc, char** argv) {
        bool testing = argc > 2 && std::string(argv[1]) == "--shot";
        self = this;
        SetProcessDPIAware();
        if (!openWindow()) return fail("Could not start OpenGL on this computer.");
        WindowsScreen screen;
        Silent silent;
        WindowsSpeaker* speakers = testing ? nullptr : new WindowsSpeaker();
        game = new Game(screen, testing ? static_cast<Speaker&>(silent) : *speakers);
        game->resize(width, height, scale);
        std::string error = game->start();
        int result = !error.empty() ? fail(error) : testing ? screenshot(argc, argv) : play();
        delete game;
        game = nullptr;
        delete speakers;
        return result;
    }

private:
    inline static App* self = nullptr;
    Game* game = nullptr;
    HWND window = nullptr;
    HDC dc = nullptr;
    int width = 1600, height = 900;
    double scale = 1;
    bool turning = false;
    POINT last = {0, 0};

    int fail(const std::string& why) { MessageBoxA(window, why.c_str(), "Solar System", MB_ICONERROR); return 1; }

    int play() {
        ShowWindow(window, SW_SHOWMAXIMIZED);
        LARGE_INTEGER rate, before, now;
        QueryPerformanceFrequency(&rate);
        QueryPerformanceCounter(&before);
        for (;;) {
            MSG msg;
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) return 0;
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            QueryPerformanceCounter(&now);
            game->frame(double(now.QuadPart - before.QuadPart) / rate.QuadPart);
            before = now;
            SwapBuffers(dc);
            if (IsIconic(window)) Sleep(30);
        }
    }

    // Used for testing: SolarSystem --shot file.bmp [seconds] [body] [dragX dragY kind] [secondsAfterThrow]
    int screenshot(int argc, char** argv) {
        ShowWindow(window, SW_SHOWNOACTIVATE);
        if (argc > 4) game->visit(argv[4]);
        game->skip(argc > 3 ? std::atof(argv[3]) : 0);
        game->frame(0);
        if (argc > 7) {                                   // pretend the mouse is dragging
            double x = width * 0.36, y = height * 0.62;
            game->key(argv[7][0]);
            game->press(x, y);
            game->move(x + std::atof(argv[5]), y + std::atof(argv[6]));
            if (argc > 8) { game->release(x + std::atof(argv[5]), y + std::atof(argv[6])); game->skip(std::atof(argv[8])); }
        }
        game->frame(0);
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

    static LRESULT CALLBACK onMessage(HWND w, UINT m, WPARAM a, LPARAM b) {
        return self && self->window == w ? self->handle(m, a, b) : DefWindowProcA(w, m, a, b);
    }
    LRESULT handle(UINT m, WPARAM a, LPARAM b) {
        POINT at = {short(LOWORD(b)), short(HIWORD(b))};
        if (m == WM_SIZE) {
            width = std::max(1, int(LOWORD(b))); height = std::max(1, int(HIWORD(b)));
            if (game) game->resize(width, height, scale);
            return 0;
        }
        if (m == WM_CLOSE) { PostQuitMessage(0); return 0; }
        if (!game) return DefWindowProcA(window, m, a, b);
        switch (m) {
        case WM_KEYDOWN: if (!game->key(int(a))) PostQuitMessage(0); return 0;
        case WM_LBUTTONDOWN: SetCapture(window); game->press(at.x, at.y); return 0;
        case WM_LBUTTONUP: ReleaseCapture(); game->release(at.x, at.y); return 0;
        case WM_RBUTTONDOWN: SetCapture(window); turning = true; last = at; return 0;
        case WM_RBUTTONUP: ReleaseCapture(); turning = false; return 0;
        case WM_MOUSEMOVE:
            if (turning) game->turn(at.x - last.x, at.y - last.y);
            last = at;
            game->move(at.x, at.y);
            return 0;
        case WM_MOUSEWHEEL: game->zoom(std::pow(0.88, short(HIWORD(a)) / 120.0)); return 0;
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
        RECT r = {0, 0, width, height};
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

// SolarSystem --bake folder   saves the surface pictures, so the web version can load them quickly.
static int bake(const std::string& folder) {
    std::vector<std::string> names = Painter::styles();
    names.push_back("sky");
    std::vector<std::thread> workers;
    for (const std::string& name : names)
        workers.emplace_back([&folder, name] {
            Picture p = Painter::paint(name);
            std::ofstream out(folder + "/" + name + ".ppm", std::ios::binary);
            out << "P6\n" << p.w << ' ' << p.h << "\n255\n";
            for (std::size_t i = 0; i < p.rgba.size(); i += 4) out.write(reinterpret_cast<char*>(&p.rgba[i]), 3);
        });
    for (std::thread& t : workers) t.join();
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 2 && std::string(argv[1]) == "--bake") return bake(argv[2]);
    // Find the systems folder even when the program is started by double-click.
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string folder(path);
    SetCurrentDirectoryA(folder.substr(0, folder.find_last_of("\\/")).c_str());
    App app;
    return app.run(argc, argv);
}
