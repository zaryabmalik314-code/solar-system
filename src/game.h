// game.h - what happens when you drag, click and press keys. Knows nothing about Windows or browsers.
// OOP topics: composition (a Game HAS a Universe and a Painter, and uses any Screen and Speaker).
#pragma once

#include <cstdlib>
#include <fstream>
#include <string>

#include "body.h"
#include "painter.h"
#include "sound.h"
#include "universe.h"

class Game {
public:
    static const int SPACE = 32, ESCAPE = 27, UP = 38, DOWN = 40;   // key numbers, the same on Windows and the web

    Game(Screen& screen, Speaker& speaker) : painter(screen), speaker(speaker) {}

    // Returns an error message, or nothing if all is well.
    std::string start() {
        painter.setup();
        bell = speaker.add(Bell().render(), false);
        whoosh = speaker.add(Whoosh().render(), false);
        boom = speaker.add(Boom().render(), false);
        Recording song("music.wav");         // put your own music.wav next to the program to hear it
        music = speaker.add(song.found() ? song.render() : Music().render(), true);
        speaker.play(music, 0.55, 1, 0);
        return open("systems/solar.txt");
    }

    void resize(int w, int h, double pixelScale) {
        bool atHome = std::fabs(wantedDistance - home()) < 0.01;
        width = std::max(1, w); height = std::max(1, h); scale = pixelScale;
        if (atHome) wantedDistance = home();
    }

    void frame(double dt) {
        dt = std::min(0.05, dt);
        messageTime -= dt;
        if (!paused) waiting += dt * speed;
        while (waiting >= Universe::STEP) { universe.step(); waiting -= Universe::STEP; }
        follow(dt);
        listen();
        draw();
    }

    // ---------------- mouse or finger ----------------
    void press(double x, double y) { holding = true; pressX = mouseX = x; pressY = mouseY = y; }
    void move(double x, double y) { mouseX = x; mouseY = y; }
    void release(double x, double y) {
        if (!holding) return;
        move(x, y);
        if (dragging()) throwBody(); else clickAt(x, y);
        holding = false;
    }
    void cancel() { holding = false; }
    void turn(double dx, double dy) {
        turning = false;
        view.yaw -= dx * 0.25 / scale;
        view.pitch = std::max(-85.0, std::min(85.0, view.pitch + dy * 0.25 / scale));
    }
    void zoom(double factor) { wantedDistance = std::max(0.8, std::min(260.0, wantedDistance * factor)); }

    // Returns false when the user wants to leave.
    bool key(int k) {
        if (k == SPACE) paused = !paused;
        if (k >= '1' && k <= '3') kind = k - '0';
        if (k == 'N') names = !names;
        if (k == 'M') { muted = !muted; speaker.mute(muted); say(muted ? "Sound off" : "Sound on"); }
        if (k == UP) speed = std::min(8.0, speed * 2);
        if (k == DOWN) speed = std::max(0.125, speed / 2);
        if (k == 'S') say(universe.save("systems/saved.txt") ? "Saved" : "Could not save");
        if (k == 'L') {
            if (!std::ifstream("systems/saved.txt")) say("Nothing saved yet. Press S first.");
            else reopen("systems/saved.txt", "Loaded");
        }
        if (k == 'R') reopen("systems/solar.txt", "");
        if (k == ESCAPE) {
            if (!focus) return false;
            goHome();
        }
        return true;
    }

    int getKind() const { return kind; }
    bool isPaused() const { return paused; }
    bool isMuted() const { return muted; }
    bool isVisiting() const { return focus != 0; }
    void showHelp(bool on) { help = on; }

    // Jump straight to a moment, for test pictures.
    void skip(double seconds) {
        for (int i = 0; i < int(seconds / Universe::STEP); i++) universe.step();
        universe.takeEvents();
        for (int i = 0; i < 80; i++) follow(0.05, true);
    }
    void visit(const std::string& name) {
        for (const Body* b : universe.all()) if (b->getName() == name) lookAt(b);
    }

private:
    Painter painter;
    Speaker& speaker;
    Universe universe;
    View view;
    int width = 1280, height = 720;
    double scale = 1, speed = 1, waiting = 0;
    bool paused = false, names = true, muted = false, help = true;
    int focus = 0;                 // id of the body the camera follows, 0 = the Sun
    double wantedDistance = 58;
    bool turning = false;          // camera is swinging to a planet's sunny side
    double lastAngle = 0;
    int kind = 1, thrown = 0;      // what the next throw makes: 1 rock, 2 giant, 3 comet
    std::string message;
    double messageTime = 0;
    bool holding = false;
    double pressX = 0, pressY = 0, mouseX = 0, mouseY = 0;
    int bell = 0, whoosh = 0, boom = 0, music = 0;

    // Camera distance that shows the whole system; further back on tall, narrow phones.
    double home() const { return 58 * std::max(1.0, 1.45 * height / width); }
    void goHome() { focus = 0; wantedDistance = home(); }
    void say(const std::string& s) { message = s; messageTime = 2.5; }

    std::string open(const std::string& file) {
        std::string error;
        if (!universe.load(file, error)) return error;
        for (int i = 0; i < 240 * 45; i++) universe.step();   // run ahead so the trails are already there
        universe.takeEvents();                                // and forget what happened meanwhile
        goHome();
        return "";
    }
    void reopen(const std::string& file, const std::string& done) {
        std::string error = open(file);
        say(error.empty() ? done : error);
    }

    Vec3 sunPos() const {
        for (const Body* b : universe.all()) if (!b->canBeSwallowed()) return b->getPos();
        return Vec3();
    }

    // ---------------- throwing ----------------
    bool dragging() const { return holding && std::hypot(mouseX - pressX, mouseY - pressY) > 10 * scale; }
    bool aim(Vec3& from, Vec3& velocity) const {   // drag = direction and speed
        Vec3 to;
        double y = sunPos().y;
        if (!painter.toPlane(pressX, pressY, y, from) || !painter.toPlane(mouseX, mouseY, y, to)) return false;
        velocity = (to - from) * 0.9;
        double v = velocity.length();
        if (v > 25) velocity = velocity * (25 / v);
        return true;
    }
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
        speaker.play(whoosh, 0.8, kind == 2 ? 0.65 : kind == 3 ? 1.5 : 1, pan(from));
    }

    // ---------------- sound ----------------
    double pan(const Vec3& p) const {
        double x, y;
        if (!painter.toScreen(p, x, y)) return 0;
        return std::max(-0.8, std::min(0.8, 1.6 * x / width - 0.8));
    }
    // Every planet has its own note: near the Sun is high, far away is low.
    void listen() {
        static const double steps[] = {24, 21, 19, 16, 14, 12, 9, 7, 4, 2, 0, -3, -5, -8, -10};
        for (const Universe::Event& e : universe.takeEvents()) {
            if (e.kind == Universe::Event::ORBIT) {
                int i = std::min(14, std::max(0, int(3.4 * std::log2(e.size / 4))));
                speaker.play(bell, 0.22, std::pow(2, steps[i] / 12), pan(e.pos));
            } else {
                speaker.play(boom, std::min(1.0, 0.45 + 0.4 * e.size), 1.25 - 0.3 * std::min(1.5, e.size), pan(e.pos));
            }
        }
    }

    // ---------------- camera ----------------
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
        if (!b->canBeSwallowed()) { goHome(); return; }
        focus = b->getId();
        turning = true;
        wantedDistance = std::max(1.6, b->getRadius() * 7) * std::max(1.0, 0.9 * height / width);
    }
    void follow(double dt, bool still = false) {
        const Body* b = universe.find(focus);
        if (!b && focus) goHome();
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
            if (!paused && !still) view.target += b->getVel() * (dt * speed);   // keep up with a moving planet
        }
        view.target += (target - view.target) * ease;
        view.distance *= std::pow(wantedDistance / view.distance, ease);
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
            painter.text(width / 2.0, 56 * s, verdict, 20, 0.95, true);
        }
        if (help) {
            static const char* kinds[] = {"", "rocky planet", "gas giant", "comet"};
            painter.text(24 * s, bottom, std::string("Drag to throw a ") + kinds[kind] + "   (1 rocky   2 giant   3 comet)", 15, 0.85);
            painter.text(24 * s, bottom - 24 * s,
                         "Click a planet to visit   Right-drag turn   Scroll zoom   Space pause   Up/Down speed   M sound   S save   L load   R restart   Esc back",
                         13, 0.50);
        }
        std::string status;
        if (paused) status = "Paused";
        else if (speed > 1) status = std::to_string(int(speed)) + "x speed";
        else if (speed < 1) status = "1/" + std::to_string(int(1 / speed)) + " speed";
        if (messageTime > 0 && !message.empty()) status = message;
        painter.text(width / 2.0, 24 * s, status, 18, 0.9, true);
        painter.end();
    }
};
