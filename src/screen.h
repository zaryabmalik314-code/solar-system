// screen.h - what the Painter needs from a computer's graphics, without saying how it is done.
// OOP topics: abstract class used as an interface. WindowsScreen (main.cpp) and WebScreen (web.cpp)
// both inherit from it, so the same solar system runs on a laptop and in a browser.
#pragma once

#include <string>
#include <vector>

struct Vertex {                 // one corner of a triangle
    float x, y, z;              // place
    float u, v;                 // which part of the picture
    unsigned char r, g, b, a;   // colour and strength
};

struct Picture {
    int w = 0, h = 0;
    std::vector<unsigned char> rgba;   // 4 numbers per pixel
};

enum Blend { SOLID, FADE, ADD };       // cover, see-through, or add light

struct Batch {                  // many triangles that share one picture
    std::vector<Vertex> vertices;
    std::vector<unsigned short> corners;
    int texture = 0;
    Blend blend = SOLID;
    bool depthTest = true, depthWrite = true;
    float matrix[16] = {};      // turns 3D places into screen places
};

class Screen {
public:
    virtual ~Screen() {}
    virtual int addTexture(const Picture& p, bool wrap) = 0;   // wrap: goes round a ball
    virtual void removeTexture(int id) = 0;
    virtual void clear(int width, int height) = 0;
    virtual void draw(const Batch& b) = 0;
    virtual Picture letters(const std::string& text, int size) = 0;

    // A surface that was painted earlier. Empty means "not here, please paint it now".
    virtual Picture ready(const std::string&) { return Picture(); }
};
