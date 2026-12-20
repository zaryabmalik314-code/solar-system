// body.h - everything that moves in space.
// OOP topics: abstract class, pure virtual functions, inheritance, overriding,
// virtual destructor, encapsulation (protected data with getters).
//
//              Body (abstract)
//     ┌──────────┼─────────┬──────────┐
//    Star      Planet     Moon      Comet
#pragma once

#include <deque>
#include <ostream>
#include <string>

#include "painter.h"
#include "vec3.h"

class Body {
public:
    Body(const std::string& name, double radius, double mass, const Vec3& pos, const Vec3& vel, const Colour& colour)
        : name(name), radius(radius), mass(mass), pos(pos), vel(vel), colour(colour), id(nextId++) {}
    virtual ~Body() {}   // virtual: deleting a Planet through a Body* must run ~Planet too

    // ---- pure virtual: every kind of body must answer these itself ----
    virtual void draw(Painter& p) const = 0;        // the solid part
    virtual void save(std::ostream& out) const = 0; // one line of a system file

    // ---- virtual with a default: override only if you are different ----
    virtual void drawLight(Painter&) const {}       // glow, tail, rings (drawn after all solid parts)
    virtual void kick(const Vec3& acceleration, double dt) { vel += acceleration * dt; }
    virtual void drift(double dt) { pos += vel * dt; age += dt; }
    virtual bool dependsOn(const Body*) const { return false; }   // a Moon depends on its planet
    virtual bool canCollide() const { return true; }
    virtual bool leavesTrail() const { return true; }
    virtual bool canBeSwallowed() const { return true; }

    void rememberPath() {
        if (!leavesTrail()) return;
        double gap = 0.12 + 0.012 * pos.length();
        if (path.empty() || (pos - path.back()).length() > gap) path.push_back(pos);
        if (path.size() > 420) path.pop_front();
    }
    void drawPath(Painter& p) const { p.trail(path, pos, colour); }

    // This body hits a smaller one and keeps its mass and momentum.
    void absorb(const Body& other) {
        vel = (vel * mass + other.vel * other.mass) / (mass + other.mass);
        mass += other.mass;
        radius = std::cbrt(radius * radius * radius + 0.3 * other.radius * other.radius * other.radius);
    }

    const std::string& getName() const { return name; }
    double getRadius() const { return radius; }
    double getMass() const { return mass; }
    const Vec3& getPos() const { return pos; }
    const Vec3& getVel() const { return vel; }
    const Colour& getColour() const { return colour; }
    int getId() const { return id; }

protected:
    std::string name;
    double radius, mass;
    Vec3 pos, vel;
    Colour colour;
    double age = 0;

private:
    int id;
    std::deque<Vec3> path;
    inline static int nextId = 1;   // static: one counter shared by every Body
};

// ---------------------------------------------------------------- Star
class Star : public Body {
public:
    Star(const std::string& name, double radius, double mass, const Vec3& pos, const Vec3& vel)
        : Body(name, radius, mass, pos, vel, Colour(1.0, 0.75, 0.35)) {}

    void draw(Painter& p) const override { p.sphere(pos, radius, "sun", age * 4, 7, false); }

    void drawLight(Painter& p) const override {
        double breathe = 1 + 0.02 * std::sin(age * 1.7);
        p.glow(pos, radius * 2.3 * breathe, Colour(1.0, 0.72, 0.30), 0.95);
        p.glow(pos, radius * 5.0 * breathe, Colour(1.0, 0.45, 0.14), 0.50);
        p.glow(pos, radius * 13, Colour(0.95, 0.34, 0.14), 0.10);
    }

    void save(std::ostream& out) const override {
        out << "star " << name << ' ' << radius << ' ' << mass << " at " << pos << " moving " << vel << '\n';
    }
    bool canBeSwallowed() const override { return false; }
};

// ---------------------------------------------------------------- Planet
class Planet : public Body {
public:
    Planet(const std::string& name, const std::string& style, double radius, double mass, const Vec3& pos,
           const Vec3& vel, double tilt, bool rings)
        : Body(name, radius, mass, pos, vel, Painter::styleColour(style)), style(style), tilt(tilt), rings(rings) {}

    void draw(Painter& p) const override { p.sphere(pos, radius, style, age * 28, tilt, true); }

    void drawLight(Painter& p) const override {
        p.glow(pos, radius * 1.55, colour, 0.30);                          // thin air around the planet
        if (rings) p.ring(pos, radius, radius * 1.35, radius * 2.45, tilt);
    }

    void save(std::ostream& out) const override {
        out << "planet " << name << ' ' << style << ' ' << radius << ' ' << mass << ' ' << tilt << ' ' << rings
            << " at " << pos << " moving " << vel << '\n';
    }

private:
    std::string style;   // which surface picture to wear
    double tilt;         // degrees the axis leans over
    bool rings;
};

// ---------------------------------------------------------------- Moon
// Planets here are drawn far bigger than real life, so a moon at a visible distance would be pulled
// away by the Sun. A Moon therefore feels only its own planet: it overrides kick() and drift().
class Moon : public Body {
public:
    Moon(const std::string& name, double radius, const Body* planet, double distance, double angle)
        : Body(name, radius, 0, Vec3(), Vec3(), Colour(0.75, 0.75, 0.78)), planet(planet) {
        offset = Vec3(std::cos(angle), 0.18 * std::sin(angle), std::sin(angle)) * distance;
        strength = 2.4 * distance * distance;              // planet's local pull
        double speed = std::sqrt(strength / distance);
        offsetVel = Vec3(std::sin(angle), -0.18 * std::cos(angle), -std::cos(angle)) * speed;
        pos = planet->getPos() + offset;
    }

    void draw(Painter& p) const override { p.sphere(pos, radius, "moon", age * 10, 0, true); }

    void kick(const Vec3&, double) override {}             // ignore everyone else's gravity
    void drift(double dt) override {
        double d = offset.length();
        offsetVel += offset * (-strength / (d * d * d) * dt);
        offset += offsetVel * dt;
        pos = planet->getPos() + offset;
        vel = planet->getVel() + offsetVel;
        age += dt;
    }
    bool dependsOn(const Body* b) const override { return b == planet; }
    bool canCollide() const override { return false; }
    bool leavesTrail() const override { return false; }   // it would only scribble over the planet's

    void save(std::ostream& out) const override {
        out << "moon " << name << ' ' << planet->getName() << ' ' << radius << ' ' << offset.length() << ' '
            << std::atan2(offset.z, offset.x) << '\n';
    }

private:
    const Body* planet;      // a Moon HAS a planet it belongs to (it does not own or delete it)
    Vec3 offset, offsetVel;  // position and speed measured from the planet
    double strength;
};

// ---------------------------------------------------------------- Comet
class Comet : public Body {
public:
    Comet(const std::string& name, double radius, double mass, const Vec3& pos, const Vec3& vel)
        : Body(name, radius, mass, pos, vel, Colour(0.55, 0.80, 1.0)) {}

    void draw(Painter& p) const override { p.sphere(pos, radius, "moon", age * 60, 20, true); }

    // Sunlight pushes the tail, so it always points away from the Sun and grows when close to it.
    void drawLight(Painter& p) const override {
        double d = pos.length();
        Vec3 away = pos.unit();
        double length = 11.0 * std::min(1.0, 9.0 / (d + 1));
        for (int i = 0; i < 70; i++) {
            double t = i / 70.0, fade = (1 - t) * (1 - t);
            p.glow(pos + away * (length * t), radius * (1.6 + 3 * t), Colour(0.35, 0.65, 1.0), 0.20 * fade);
            p.glow(pos + away * (length * 0.75 * t) - vel * (0.30 * t * t), radius * (1.6 + 5 * t),
                   Colour(1.0, 0.85, 0.65), 0.10 * fade);
        }
        p.glow(pos, radius * 5, Colour(0.7, 0.9, 1.0), 0.8);
    }

    void save(std::ostream& out) const override {
        out << "comet " << name << ' ' << radius << ' ' << mass << " at " << pos << " moving " << vel << '\n';
    }
};
