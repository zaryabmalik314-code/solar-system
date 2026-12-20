// universe.h - owns every body, applies gravity, handles crashes, loads and saves system files.
// OOP topics: run-time polymorphism (one list of Body*), destructor, file handling.
#pragma once

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "body.h"

class Universe {
public:
    static constexpr double G = 1.0;
    static constexpr double STEP = 1.0 / 240;   // seconds of simulation per physics step

    Universe() {}
    ~Universe() { clear(); }
    Universe(const Universe&) = delete;              // it owns pointers, so copying is forbidden
    Universe& operator=(const Universe&) = delete;

    // Things worth a sound: a crash, or a planet finishing a trip around the Sun.
    struct Event { enum Kind { CRASH, ORBIT } kind; Vec3 pos; double size; };
    std::vector<Event> takeEvents() {
        std::vector<Event> out;
        out.swap(events);
        return out;
    }

    void add(Body* b) { bodies.push_back(b); }
    void clear() {
        for (Body* b : bodies) delete b;             // ~Body is virtual, so the right destructor runs
        bodies.clear();
        flashes.clear();
    }
    const std::vector<Body*>& all() const { return bodies; }
    const Body* find(int id) const {
        for (const Body* b : bodies) if (b->getId() == id) return b;
        return nullptr;
    }

    // One step of "leapfrog": half the push, move, half the push. Unlike the simplest method
    // (move, then push) it keeps orbits closed instead of letting them spiral outwards.
    void step() {
        push(STEP / 2);
        const Body* sun = heaviest();
        Vec3 centre = sun ? sun->getPos() : Vec3();
        for (Body* b : bodies) {
            Vec3 before = b->getPos() - centre;
            b->drift(STEP);
            Vec3 after = b->getPos() - centre;
            if (b != sun && b->canCollide() && after.x > 0 && before.z * after.z <= 0 && before.z != after.z)
                events.push_back(Event{Event::ORBIT, b->getPos(), after.length()});
        }
        push(STEP / 2);
        crashes();
        for (Body* b : bodies) b->rememberPath();
        for (std::size_t i = 0; i < flashes.size();) {
            flashes[i].age += STEP;
            if (flashes[i].age > 1.2) flashes.erase(flashes.begin() + i); else i++;
        }
    }

    // The heart of polymorphism: one loop, and each body draws itself in its own way.
    void draw(Painter& p) const {
        for (const Body* b : bodies) b->draw(p);
        for (const Body* b : bodies) b->drawPath(p);
        for (const Body* b : bodies) b->drawLight(p);
        for (const Flash& f : flashes) {
            double t = f.age / 1.2;
            p.glow(f.pos, f.size * (1 + 5 * t), f.colour, (1 - t) * (1 - t));
            p.glow(f.pos, f.size * 2 * (1 - t), Colour(1, 1, 1), 1 - t);
        }
    }

    // Newton's law: every mass pulls, strength G*m / distance^2. The small 0.02 stops the pull
    // becoming infinite when two centres nearly touch.
    Vec3 gravityAt(const Vec3& point, const Body* ignore = nullptr) const {
        Vec3 total;
        for (const Body* b : bodies) {
            if (b == ignore || b->getMass() <= 0) continue;
            Vec3 d = b->getPos() - point;
            double r2 = d.dot(d) + 0.02;
            total += d * (G * b->getMass() / (r2 * std::sqrt(r2)));
        }
        return total;
    }

    // Speed that gives a circular orbit around the heaviest body.
    Vec3 orbitVelocity(const Vec3& point) const {
        const Body* sun = heaviest();
        if (!sun) return Vec3();
        Vec3 d = point - sun->getPos();
        double speed = std::sqrt(G * sun->getMass() / d.length());
        return sun->getVel() + Vec3(d.z, 0, -d.x).unit() * speed;
    }

    // Where would a planet thrown from here go? Also says in words what will happen to it.
    std::vector<Vec3> predict(Vec3 p, Vec3 v, std::string& verdict) const {
        std::vector<Vec3> path;
        const Body* sun = heaviest();
        const double dt = 1.0 / 60;
        verdict = "will orbit the Sun";
        for (int i = 0; i < 1500 && sun; i++) {
            v += gravityAt(p) * dt;
            p += v * dt;
            if (i % 5 == 0) path.push_back(p);
            if ((p - sun->getPos()).length() < sun->getRadius()) { verdict = "will crash into the Sun"; return path; }
        }
        if (sun) {
            double energy = v.dot(v) / 2 - G * sun->getMass() / (p - sun->getPos()).length();
            if (energy >= 0) verdict = "will fly away forever";
        }
        return path;
    }

    // ---------------- files ----------------
    // One body per line, # starts a comment:
    //   star   <name> <radius> <mass>                          at x y z  moving vx vy vz
    //   planet <name> <style> <radius> <mass> <tilt> <rings>   at x y z  moving vx vy vz
    //   comet  <name> <radius> <mass>                          at x y z  moving vx vy vz
    //   moon   <name> <planet> <radius> <distance> <angle>
    // "orbit" instead of "moving vx vy vz" works out the speed for a circular orbit.
    bool load(const std::string& file, std::string& error) {
        std::ifstream in(file);
        if (!in) { error = "Cannot open " + file; return false; }
        clear();
        std::string line;
        for (int number = 1; std::getline(in, line); number++) {
            std::istringstream words(line.substr(0, line.find('#')));
            std::string kind;
            if (!(words >> kind)) continue;
            Body* b = read(kind, words);
            if (!b) { error = file + ", line " + std::to_string(number) + ": cannot understand this line"; return false; }
            add(b);
        }
        return true;
    }

    bool save(const std::string& file) const {
        std::ofstream out(file);
        out << "# Saved by Solar System\n";
        for (const Body* b : bodies) b->save(out);   // each kind writes its own line
        return static_cast<bool>(out);
    }

private:
    struct Flash { Vec3 pos; Colour colour; double size, age; };

    std::vector<Body*> bodies;
    std::vector<Flash> flashes;
    std::vector<Event> events;

    const Body* heaviest() const {
        const Body* best = nullptr;
        for (const Body* b : bodies) if (!best || b->getMass() > best->getMass()) best = b;
        return best;
    }

    void push(double dt) {
        std::vector<Vec3> a(bodies.size());
        for (std::size_t i = 0; i < bodies.size(); i++) a[i] = gravityAt(bodies[i]->getPos(), bodies[i]);
        for (std::size_t i = 0; i < bodies.size(); i++) bodies[i]->kick(a[i], dt);
    }

    void crashes() {
        for (std::size_t i = 0; i < bodies.size(); i++) {
            for (std::size_t j = i + 1; j < bodies.size(); j++) {
                Body *a = bodies[i], *b = bodies[j];
                if (!a->canCollide() || !b->canCollide()) continue;
                if ((a->getPos() - b->getPos()).length() > 0.85 * (a->getRadius() + b->getRadius())) continue;
                if (!a->canBeSwallowed() && !b->canBeSwallowed()) continue;
                Body* big = a->getMass() >= b->getMass() ? a : b;
                Body* small = big == a ? b : a;
                flashes.push_back(Flash{small->getPos(), small->getColour() * 0.5 + Colour(0.5, 0.4, 0.2), 1.2 + small->getRadius(), 0});
                events.push_back(Event{Event::CRASH, small->getPos(), small->getRadius()});
                big->absorb(*small);
                remove(small);
                return;                              // the list changed: look again next step
            }
        }
        for (Body* b : bodies)
            if (b->canBeSwallowed() && b->getPos().length() > 500) { remove(b); return; }   // gone for good
    }

    void remove(Body* gone) {
        std::vector<Body*> keep;
        for (Body* b : bodies) {
            if (b != gone && !b->dependsOn(gone)) keep.push_back(b);
        }
        for (Body* b : bodies) if (b != gone && b->dependsOn(gone)) delete b;
        delete gone;
        bodies.swap(keep);
    }

    bool readMotion(std::istream& in, Vec3& pos, Vec3& vel) const {
        std::string at, how;
        if (!(in >> at >> pos >> how) || at != "at") return false;
        if (how == "orbit") { vel = orbitVelocity(pos); return true; }
        return how == "moving" && static_cast<bool>(in >> vel);
    }

    Body* read(const std::string& kind, std::istream& in) const {
        std::string name, style, parent;
        double radius, mass, tilt;
        bool rings;
        Vec3 pos, vel;
        if (kind == "star" && in >> name >> radius >> mass && readMotion(in, pos, vel))
            return new Star(name, radius, mass, pos, vel);
        if (kind == "planet" && in >> name >> style >> radius >> mass >> tilt >> rings && Painter::knows(style) && readMotion(in, pos, vel))
            return new Planet(name, style, radius, mass, pos, vel, tilt, rings);
        if (kind == "comet" && in >> name >> radius >> mass && readMotion(in, pos, vel))
            return new Comet(name, radius, mass, pos, vel);
        double distance, angle;
        if (kind == "moon" && in >> name >> parent >> radius >> distance >> angle)
            for (const Body* b : bodies)
                if (b->getName() == parent) return new Moon(name, radius, b, distance, angle);
        return nullptr;
    }
};
