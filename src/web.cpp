// web.cpp - the browser version. Emscripten turns this C++ into WebAssembly.
// OOP topics: WebScreen and WebSpeaker fill in the same abstract classes as the Windows ones,
// so Game, Universe, Body and every planet run here without a single change.
#include <GLES2/gl2.h>
#include <emscripten.h>
#include <emscripten/html5.h>

#include "game.h"

// ---------------- small pieces of JavaScript ----------------
// Browser draws the text on a hidden canvas, then C++ copies the pixels.
EM_JS(int, js_text_start, (const char* text, int size), {
    const s = UTF8ToString(text);
    const c = Module.textCanvas || (Module.textCanvas = document.createElement('canvas'));
    const g = c.getContext('2d', { willReadFrequently : true });
    const font = size + 'px "Segoe UI", system-ui, -apple-system, Roboto, sans-serif';
    g.font = font;
    c.width = Math.ceil(g.measureText(s).width) + 2;
    c.height = Math.ceil(size * 1.35);
    g.font = font;                       // changing the size forgets the font
    g.fillStyle = '#fff';
    g.textBaseline = 'middle';
    g.fillText(s, 1, c.height / 2);
    return c.width;
});
EM_JS(int, js_text_height, (), { return Module.textCanvas.height; });
EM_JS(void, js_text_copy, (unsigned char* to), {
    const c = Module.textCanvas;
    HEAPU8.set(c.getContext('2d').getImageData(0, 0, c.width, c.height).data, to);
});

// Planet surfaces the page has already downloaded.
EM_JS(int, js_picture_width, (const char* name), {
    const p = Module.pictures[UTF8ToString(name)];
    return p ? p.width : 0;
});
EM_JS(int, js_picture_height, (const char* name), { return Module.pictures[UTF8ToString(name)].height; });
EM_JS(void, js_picture_copy, (const char* name, unsigned char* to), {
    const key = UTF8ToString(name);
    HEAPU8.set(Module.pictures[key].data, to);
    delete Module.pictures[key];
});

EM_JS(int, js_sound_add, (const float* samples, int frames, int rate, int repeats), {
    const Audio = window.AudioContext || window.webkitAudioContext;
    if (!Audio) return -1;
    if (!Module.audio) {
        const ctx = new Audio();
        const gain = ctx.createGain();
        gain.connect(ctx.destination);
        Module.audio = { ctx : ctx, gain : gain, clips : [] };
    }
    const a = Module.audio;
    const buffer = a.ctx.createBuffer(2, frames, rate);
    const left = buffer.getChannelData(0);
    const right = buffer.getChannelData(1);
    const from = samples >> 2;
    for (let i = 0; i < frames; i++) {
        left[i] = HEAPF32[from + 2 * i];
        right[i] = HEAPF32[from + 2 * i + 1];
    }
    a.clips.push({ buffer : buffer, repeats : repeats });
    return a.clips.length - 1;
});
EM_JS(void, js_sound_play, (int sound, double volume, double pitch, double pan), {
    const a = Module.audio;
    if (!a || sound < 0) return;
    const clip = a.clips[sound];
    if (!clip.repeats && a.ctx.state !== 'running') return;   // browsers stay silent until the first click
    const source = a.ctx.createBufferSource();
    source.buffer = clip.buffer;
    source.loop = !!clip.repeats;
    source.playbackRate.value = pitch;
    const gain = a.ctx.createGain();
    gain.gain.value = volume;
    source.connect(gain);
    if (a.ctx.createStereoPanner) {
        const p = a.ctx.createStereoPanner();
        p.pan.value = pan;
        gain.connect(p);
        p.connect(a.gain);
    } else {
        gain.connect(a.gain);
    }
    source.start();
});
EM_JS(void, js_sound_mute, (int on), {
    const a = Module.audio;
    if (a) a.gain.gain.setTargetAtTime(on ? 0 : 1, a.ctx.currentTime, 0.08);
});

// ---------------------------------------------------------------- pictures
class WebScreen : public Screen {
public:
    bool open() {
        EmscriptenWebGLContextAttributes want;
        emscripten_webgl_init_context_attributes(&want);
        want.alpha = false;
        want.antialias = true;
        EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = emscripten_webgl_create_context("#space", &want);
        if (context <= 0) return false;
        emscripten_webgl_make_context_current(context);

        GLuint program = glCreateProgram();
        glAttachShader(program, shader(GL_VERTEX_SHADER,
            "attribute vec3 place; attribute vec2 spot; attribute vec4 paint;"
            "uniform mat4 matrix; varying vec2 vSpot; varying vec4 vPaint;"
            "void main() { gl_Position = matrix * vec4(place, 1.0); vSpot = spot; vPaint = paint; }"));
        glAttachShader(program, shader(GL_FRAGMENT_SHADER,
            "precision mediump float; uniform sampler2D picture; varying vec2 vSpot; varying vec4 vPaint;"
            "void main() { gl_FragColor = texture2D(picture, vSpot) * vPaint; }"));
        const char* names[] = {"place", "spot", "paint"};
        for (int i = 0; i < 3; i++) glBindAttribLocation(program, i, names[i]);
        glLinkProgram(program);
        GLint ok = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) return false;
        glUseProgram(program);
        matrix = glGetUniformLocation(program, "matrix");
        GLuint buffers[2];
        glGenBuffers(2, buffers);
        glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
        for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, x)));
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, r)));
        return true;
    }

    int addTexture(const Picture& p, bool wrap) override {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        bool powerOfTwo = (p.w & (p.w - 1)) == 0 && (p.h & (p.h - 1)) == 0;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, powerOfTwo ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p.w, p.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.rgba.data());
        if (powerOfTwo) glGenerateMipmap(GL_TEXTURE_2D);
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
        glBindTexture(GL_TEXTURE_2D, b.texture);
        if (b.depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        glDepthMask(b.depthWrite);
        if (b.blend == SOLID) glDisable(GL_BLEND); else glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, b.blend == ADD ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        glUniformMatrix4fv(matrix, 1, GL_FALSE, b.matrix);
        glBufferData(GL_ARRAY_BUFFER, b.vertices.size() * sizeof(Vertex), b.vertices.data(), GL_STREAM_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, b.corners.size() * 2, b.corners.data(), GL_STREAM_DRAW);
        glDrawElements(GL_TRIANGLES, GLsizei(b.corners.size()), GL_UNSIGNED_SHORT, nullptr);
    }

    Picture letters(const std::string& s, int size) override {
        Picture p;
        p.w = js_text_start(s.c_str(), size);
        p.h = js_text_height();
        p.rgba.resize(p.w * p.h * 4);
        js_text_copy(p.rgba.data());
        for (std::size_t i = 0; i < p.rgba.size(); i += 4) p.rgba[i] = p.rgba[i + 1] = p.rgba[i + 2] = 255;
        return p;
    }

    Picture ready(const std::string& name) override {
        Picture p;
        p.w = js_picture_width(name.c_str());
        if (!p.w) return p;
        p.h = js_picture_height(name.c_str());
        p.rgba.resize(std::size_t(p.w) * p.h * 4);
        js_picture_copy(name.c_str(), p.rgba.data());
        return p;
    }

private:
    GLint matrix = 0;
    static GLuint shader(GLenum kind, const char* code) {
        GLuint s = glCreateShader(kind);
        glShaderSource(s, 1, &code, nullptr);
        glCompileShader(s);
        return s;
    }
};

// ---------------------------------------------------------------- sound
class WebSpeaker : public Speaker {
public:
    int add(const std::vector<float>& samples, bool repeats) override {
        return js_sound_add(samples.data(), int(samples.size() / 2), Sound::RATE, repeats);
    }
    void play(int sound, double volume, double pitch, double pan) override { js_sound_play(sound, volume, pitch, pan); }
    void mute(bool on) override { js_sound_mute(on); }
};

// ---------------------------------------------------------------- talking to the page
static WebScreen screen;
static WebSpeaker speaker;
static Game game(screen, speaker);
static double before = 0;

static void everyFrame() {
    double now = emscripten_get_now() / 1000;
    game.frame(before ? now - before : 0);
    before = now;
}

extern "C" {
EMSCRIPTEN_KEEPALIVE int web_start(int w, int h, double scale) {   // 0 = fine
    if (!screen.open()) return 1;
    game.showHelp(false);                                          // the page has buttons instead
    game.resize(w, h, scale);
    if (!game.start().empty()) return 2;
    emscripten_set_main_loop(everyFrame, 0, 0);
    return 0;
}
EMSCRIPTEN_KEEPALIVE void web_resize(int w, int h, double scale) { game.resize(w, h, scale); }
EMSCRIPTEN_KEEPALIVE void web_press(double x, double y) { game.press(x, y); }
EMSCRIPTEN_KEEPALIVE void web_move(double x, double y) { game.move(x, y); }
EMSCRIPTEN_KEEPALIVE void web_release(double x, double y) { game.release(x, y); }
EMSCRIPTEN_KEEPALIVE void web_cancel() { game.cancel(); }
EMSCRIPTEN_KEEPALIVE void web_turn(double dx, double dy) { game.turn(dx, dy); }
EMSCRIPTEN_KEEPALIVE void web_zoom(double factor) { game.zoom(factor); }
EMSCRIPTEN_KEEPALIVE void web_key(int k) { game.key(k); }
EMSCRIPTEN_KEEPALIVE int web_state() {
    return game.getKind() | game.isPaused() << 2 | game.isMuted() << 3 | game.isVisiting() << 4;
}
}
