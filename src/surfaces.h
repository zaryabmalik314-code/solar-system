// surfaces.h - paints the planet surfaces in code (no picture files).
// Perlin noise gives smooth random patterns; each style turns them into colours.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "vec3.h"

class Noise {
public:
    static double at(double x, double y, double z) {
        int X = int(std::floor(x)), Y = int(std::floor(y)), Z = int(std::floor(z));
        x -= X; y -= Y; z -= Z;
        double u = fade(x), v = fade(y), w = fade(z), r[2];
        for (int k = 0; k < 2; k++) {
            double a = mix(grad(X, Y, Z + k, x, y, z - k), grad(X + 1, Y, Z + k, x - 1, y, z - k), u);
            double b = mix(grad(X, Y + 1, Z + k, x, y - 1, z - k), grad(X + 1, Y + 1, Z + k, x - 1, y - 1, z - k), u);
            r[k] = mix(a, b, v);
        }
        return mix(r[0], r[1], w);
    }
    // Several layers, each finer and weaker. Result is roughly -1 to 1.
    static double layers(const Vec3& p, double scale, int count) {
        double sum = 0, strength = 1;
        for (int i = 0; i < count; i++) {
            sum += strength * at(p.x * scale + 17 * i, p.y * scale + 5 * i, p.z * scale - 9 * i);
            scale *= 2.03;
            strength *= 0.52;
        }
        return sum * 1.25;
    }
    static double mix(double a, double b, double t) { return a + (b - a) * t; }

private:
    static double fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }
    static double grad(int X, int Y, int Z, double x, double y, double z) {
        unsigned h = unsigned(X) * 374761393u + unsigned(Y) * 668265263u + unsigned(Z) * 2147483647u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        h &= 15;
        double a = h < 8 ? x : y, b = h < 4 ? y : (h == 12 || h == 14 ? x : z);
        return ((h & 1) ? -a : a) + ((h & 2) ? -b : b);
    }
};

class Surface {
public:
    static double smooth(double lo, double hi, double v) {
        double t = std::max(0.0, std::min(1.0, (v - lo) / (hi - lo)));
        return t * t * (3 - 2 * t);
    }
    static Colour mix(const Colour& a, const Colour& b, double t) { return a + (b - a) * t; }

    // Colour of a style at a point p on a ball of radius 1 (p.y is north).
    static Colour colour(const std::string& style, const Vec3& p) {
        double n = Noise::layers(p, 2.2, 6);
        double fine = Noise::layers(p, 9, 4);
        double north = std::fabs(p.y);

        if (style == "sun") {
            double cells = std::fabs(Noise::layers(p, 7, 4)), spots = smooth(0.35, 0.6, Noise::layers(p, 2.6, 4));
            Colour c = mix(Colour(1.0, 0.90, 0.58), Colour(1.0, 0.66, 0.24), smooth(0.0, 0.6, cells));
            return mix(c, Colour(0.85, 0.36, 0.08), 0.45 * spots);
        }
        if (style == "earth") {
            double land = Noise::layers(p + Vec3(3.1, 0.4, 1.7), 1.7, 7);
            Colour sea = mix(Colour(0.02, 0.10, 0.30), Colour(0.05, 0.32, 0.50), smooth(-0.22, 0.05, land));
            Colour ground = mix(Colour(0.13, 0.36, 0.12), Colour(0.62, 0.50, 0.28), smooth(-0.1, 0.35, n + 0.35 - north));
            Colour c = mix(sea, ground * (0.9 + 0.4 * fine), smooth(0.045, 0.07, land));
            c = mix(c, Colour(0.95, 0.97, 1.0), smooth(0.83, 0.89, north + 0.08 * n));
            Vec3 swirl = p + Vec3(n, fine * 0.2, -n) * 0.22;
            return mix(c, Colour(1, 1, 1), 0.88 * smooth(0.08, 0.42, Noise::layers(swirl + Vec3(9, 2, 4), 2.6, 6)));
        }
        if (style == "mars") {
            Colour c = mix(Colour(0.80, 0.40, 0.20), Colour(0.36, 0.16, 0.10), smooth(-0.05, 0.4, n + 0.3 * fine));
            c = mix(c, Colour(0.92, 0.60, 0.36), 0.6 * smooth(0.1, 0.5, -n));
            return mix(c, Colour(0.97, 0.95, 0.93), smooth(0.92, 0.95, north + 0.05 * fine));
        }
        if (style == "venus") {
            double s = Noise::layers(Vec3(p.x + n * 0.4, p.y * 2.6, p.z - n * 0.4), 1.8, 5);
            return mix(Colour(0.78, 0.52, 0.26), Colour(0.99, 0.88, 0.64), smooth(-0.4, 0.4, s));
        }
        if (style == "jupiter")
            return spot(bands(p, n, 15, Colour(0.93, 0.86, 0.74), Colour(0.66, 0.40, 0.25), Colour(0.82, 0.66, 0.50)), p,
                        Colour(0.74, 0.27, 0.15));
        if (style == "saturn")
            return bands(p, n * 0.4, 18, Colour(0.95, 0.86, 0.64), Colour(0.78, 0.64, 0.42), Colour(0.88, 0.76, 0.54));
        if (style == "uranus")
            return bands(p, n * 0.3, 7, Colour(0.66, 0.90, 0.92), Colour(0.52, 0.80, 0.86), Colour(0.60, 0.86, 0.90));
        if (style == "neptune") {
            Colour c = bands(p, n * 0.8, 9, Colour(0.22, 0.42, 0.92), Colour(0.12, 0.24, 0.68), Colour(0.18, 0.34, 0.82));
            double streak = Noise::layers(Vec3(p.x, p.y * 7, p.z), 2, 4);
            return mix(c, Colour(0.85, 0.93, 1.0), 0.7 * smooth(0.36, 0.6, streak));
        }
        // the ones you throw in
        if (style == "coral")
            return spot(bands(p, n, 12, Colour(0.99, 0.80, 0.70), Colour(0.80, 0.30, 0.34), Colour(0.93, 0.54, 0.46)), p,
                        Colour(1, 0.93, 0.85));
        if (style == "teal")
            return bands(p, n, 13, Colour(0.68, 0.94, 0.84), Colour(0.06, 0.42, 0.46), Colour(0.24, 0.68, 0.64));
        if (style == "violet")
            return bands(p, n, 11, Colour(0.86, 0.76, 0.98), Colour(0.34, 0.20, 0.60), Colour(0.60, 0.44, 0.84));
        if (style == "lava") {
            double crack = 1 - smooth(0.0, 0.10, std::fabs(Noise::layers(p, 3, 5)));
            return mix(Colour(0.20, 0.13, 0.12) * (1 + fine), Colour(1.0, 0.48, 0.08), crack);
        }
        if (style == "jade") {
            Colour c = mix(Colour(0.10, 0.36, 0.30), Colour(0.55, 0.78, 0.46), smooth(-0.3, 0.4, n));
            return mix(c, Colour(0.94, 1, 0.96), 0.8 * smooth(0.15, 0.5, Noise::layers(p + Vec3(4, 4, 4), 3, 5)));
        }
        // mercury, moon: grey rock with craters
        double crater = 0;
        for (int i = 0; i < 60; i++) {
            double a = i * 2.39996, y = 1 - (i + 0.5) / 30.0, r = std::sqrt(1 - y * y);
            Vec3 c(std::cos(a) * r, y, std::sin(a) * r);
            double size = 0.06 + 0.13 * std::fabs(std::sin(i * 12.99)), d = (p - c).length() / size;
            if (d < 1.3) crater += d < 1 ? -0.16 * (1 - d * d) - 0.05 : 0.16 * (1.3 - d) / 0.3;
        }
        Colour base = style == "mercury" ? Colour(0.62, 0.54, 0.47) : Colour(0.66, 0.66, 0.68);
        return base * std::max(0.15, 0.92 + 0.5 * n + 0.25 * fine + crater);
    }

private:
    static Colour bands(const Vec3& p, double wobble, double count, const Colour& a, const Colour& b, const Colour& c) {
        double y = p.y + 0.035 * wobble;
        double wave = 0.5 + 0.5 * std::sin(y * count + 1.4 * std::sin(y * count * 0.43 + 1));
        double streak = Noise::layers(Vec3(p.x * 0.7, y * 9, p.z * 0.7), 1.6, 5);
        Colour out = mix(a, b, smooth(0.25, 0.85, wave + 0.35 * streak));
        out = mix(out, c, smooth(0.0, 0.5, streak));
        return out * (1 - 0.35 * smooth(0.72, 1.0, std::fabs(p.y)));
    }
    static Colour spot(const Colour& c, const Vec3& p, const Colour& s) {
        double lon = std::atan2(p.z, p.x) - 0.9, dy = (p.y + 0.36) / 0.13, dx = lon / 0.30;
        double d = std::sqrt(dx * dx + dy * dy);
        return mix(mix(c, Colour(0.97, 0.90, 0.80), 0.7 * (1 - smooth(1.0, 1.35, d))), s, 1 - smooth(0.75, 1.0, d));
    }
};
