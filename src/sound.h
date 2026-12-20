// sound.h - music and effects. Effects are made with maths; Recording reads a .wav file.
// OOP topics: two abstract classes. Sound says what something sounds like; Speaker plays it.
//
//              Sound (abstract)                        Speaker (abstract)
//     ┌──────────┼─────────┬─────────┐            ┌─────────┼───────────┐
//   Music/     Bell     Whoosh     Boom        Silent  WindowsSpeaker  WebSpeaker
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include "surfaces.h"

struct Stereo { double left, right; };

class Sound {
public:
    static const int RATE = 24000;                 // samples per second
    virtual ~Sound() {}
    virtual double seconds() const = 0;
    virtual Stereo at(double t) const = 0;         // air pressure at time t, from -1 to 1
    virtual bool repeats() const { return false; }

    // Writes the sound out as left, right, left, right ... and adds an echo, like a huge empty hall.
    virtual std::vector<float> render() const {
        int n = int(seconds() * RATE), total = repeats() ? n : n + 2 * RATE;
        std::vector<float> dry(2 * total, 0.0f), out(2 * total);
        for (int i = 0; i < n; i++) {
            Stereo s = at(double(i) / RATE);       // runs the version that belongs to the real object
            dry[2 * i] = float(s.left);
            dry[2 * i + 1] = float(s.right);
        }
        const int delays[2][4] = {{1423, 1777, 2111, 2503}, {1493, 1831, 2203, 2399}};
        for (int side = 0; side < 2; side++) {
            std::vector<float> wet(total, 0.0f);
            for (int d : delays[side]) {
                std::vector<float> line(d, 0.0f);
                int k = 0;
                float soft = 0;
                // Repeating music goes round twice so its end echoes into its own beginning.
                for (int round = repeats() ? 0 : 1; round < 2; round++)
                    for (int i = 0; i < total; i++) {
                        float back = line[k];
                        soft += 0.45f * (back - soft);
                        line[k] = dry[2 * i + side] + 0.80f * soft;
                        k = (k + 1) % d;
                        if (round == 1) wet[i] += back;
                    }
            }
            for (int i = 0; i < total; i++) out[2 * i + side] = 0.75f * dry[2 * i + side] + 0.14f * wet[i];
        }
        if (!repeats())                            // fade the very end so it cannot click
            for (int i = 0; i < RATE / 2; i++)
                for (int side = 0; side < 2; side++) out[2 * (total - 1 - i) + side] *= float(i) / (RATE / 2);
        return out;
    }

protected:
    // A sine wave. Sound needs tens of millions of these, so they are looked up in a ready-made list.
    static double wave(double frequency, double t) {
        static const std::vector<float> list = [] {
            std::vector<float> v(4097);
            for (int i = 0; i <= 4096; i++) v[i] = float(std::sin(2 * 3.14159265358979 * i / 4096));
            return v;
        }();
        double x = frequency * t;
        x = (x - std::floor(x)) * 4096;
        int i = int(x);
        return list[i] + (list[i + 1] - list[i]) * (x - i);
    }
};

// Four slow chords that melt into each other.
class Music : public Sound {
public:
    double seconds() const override { return 40; }
    bool repeats() const override { return true; }
    Stereo at(double t) const override {
        static const double chords[4][5] = {{110.00, 164.81, 220.00, 261.63, 493.88},    // A minor 9
                                            {87.31, 174.61, 220.00, 261.63, 392.00},     // F major 9
                                            {130.81, 196.00, 246.94, 329.63, 587.33},    // C major 9
                                            {98.00, 146.83, 246.94, 293.66, 440.00}};    // G 9
        Stereo out = {0, 0};
        for (int c = 0; c < 4; c++) {
            double own = std::fmod(t - 10 * c + 40, 40);      // time since this chord began
            if (own >= 15) continue;
            double loud = Surface::smooth(0, 5, own) * (1 - Surface::smooth(10, 15, own));
            for (int n = 0; n < 5; n++) {
                double f = chords[c][n], level = (n == 4 ? 0.28 : 1.0) * (0.80 + 0.20 * wave(0.08 + 0.027 * n, own + 3 * n));
                out.left += loud * level * voice(f * 0.9985, own);
                out.right += loud * level * voice(f * 1.0015, own);
            }
        }
        out.left *= 0.11;
        out.right *= 0.11;
        return out;
    }

private:
    static double voice(double f, double t) { return wave(f, t) + 0.28 * wave(2 * f, t) + 0.09 * wave(3 * f, t); }
};

// Music from a .wav file (16 bit, one channel, 24000 samples per second).
class Recording : public Sound {
public:
    explicit Recording(const std::string& file) {
        std::ifstream in(file, std::ios::binary);
        char header[44];                           // a .wav starts with 44 bytes about the sound
        std::int16_t s;
        if (in.read(header, 44))
            while (in.read(reinterpret_cast<char*>(&s), 2)) samples.push_back(s / 32768.0f);
    }
    bool found() const { return !samples.empty(); }
    double seconds() const override { return double(samples.size()) / RATE; }
    bool repeats() const override { return true; }
    Stereo at(double t) const override {
        double s = samples[std::size_t(t * RATE + 0.5) % samples.size()];
        return Stereo{s, s};
    }
    std::vector<float> render() const override {   // already finished music: no echo added
        std::vector<float> out;
        for (float s : samples) { out.push_back(s); out.push_back(s); }
        return out;
    }

private:
    std::vector<float> samples;
};

// Rings each time a planet finishes a trip around the Sun.
class Bell : public Sound {
public:
    static constexpr double NOTE = 440;
    double seconds() const override { return 3; }
    Stereo at(double t) const override {
        double start = std::min(1.0, t / 0.006), end = Surface::smooth(0, 0.5, 3 - t);
        double s = wave(NOTE, t) * std::exp(-1.8 * t) + 0.30 * wave(2 * NOTE, t) * std::exp(-3.2 * t) + 0.16 * wave(3.01 * NOTE, t) * std::exp(-6 * t);
        return Stereo{0.5 * s * start * end, 0.5 * s * start * end};
    }
};

// Something thrown through space.
class Whoosh : public Sound {
public:
    double seconds() const override { return 1.1; }
    Stereo at(double t) const override {
        double loud = Surface::smooth(0, 0.18, t) * (1 - Surface::smooth(0.2, 1.1, t));
        double place = 350 * t + 1500 * t * (1 - 0.45 * t);   // rises, then settles
        return Stereo{loud * 0.9 * air(place, 0.3), loud * 0.9 * air(place, 7.3)};
    }

private:
    static double air(double x, double side) { return Noise::at(x, side, 0.5) + 0.5 * Noise::at(2.1 * x, side, 3.5); }
};

// A planet hitting something.
class Boom : public Sound {
public:
    double seconds() const override { return 2.4; }
    Stereo at(double t) const override {
        double phase = 34 * t + 12 * (1 - std::exp(-6 * t));  // falls from about 106 to 34 Hz
        double start = std::min(1.0, t / 0.004), end = Surface::smooth(0, 0.4, 2.4 - t);
        double deep = std::sin(2 * 3.14159265358979 * phase) * std::exp(-1.9 * t);
        double crack = Noise::at(2600 * t, 0.2, 0.7) * std::exp(-14 * t), dust = std::exp(-2.6 * t);
        return Stereo{start * end * (0.75 * deep + 0.5 * crack + 0.55 * dust * Noise::at(240 * t, 1.3, 0.4)),
                      start * end * (0.75 * deep + 0.5 * crack + 0.55 * dust * Noise::at(240 * t, 9.3, 0.4))};
    }
};

class Speaker {
public:
    virtual ~Speaker() {}
    virtual int add(const std::vector<float>& samples, bool repeats) = 0;             // returns a number for play()
    virtual void play(int sound, double volume, double pitch, double pan) = 0;        // pan: -1 left, 1 right
    virtual void mute(bool on) = 0;
};

class Silent : public Speaker {    // for tests, or a computer without sound
public:
    int add(const std::vector<float>&, bool) override { return 0; }
    void play(int, double, double, double) override {}
    void mute(bool) override {}
};
