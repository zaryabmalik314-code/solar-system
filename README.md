# Solar System

A 3D solar system in C++ that runs on real gravity. Throw in your own planets and see if they orbit, crash or fly away.

**Play it in your browser: https://zaryabmalik314-code.github.io/solar-system/**

Zaryab Malik, Roll No. 069, BS-CMAI, Lahore Garrison University.

![The system with a thrown-in purple planet](pictures/system.png)

![Saturn](pictures/saturn.png)

## Run on Windows

```powershell
.\build.ps1
```

Needs only g++ on Windows. No extra library: it uses OpenGL, which comes with Windows. All planet pictures and sound effects are made by the code.

The website runs the same C++ classes, compiled to WebAssembly on every push (`.github/workflows/web.yml`).

## Controls

| Do this | To |
|---|---|
| Drag with left mouse | Throw a planet. The dotted line shows where it will go |
| 1, 2, 3 | Choose rocky planet, gas giant or comet |
| Click a planet | Visit it. Esc goes back |
| Drag with right mouse, scroll | Turn, zoom |
| Space, Up, Down | Pause, faster, slower |
| S, L, R | Save, load, restart |
| N, M | Names, sound on or off |

## Classes

```
Body (abstract)     Screen (abstract)     Speaker (abstract)    Sound (abstract)
 ├─ Star             ├─ WindowsScreen      ├─ WindowsSpeaker     ├─ Recording
 ├─ Planet           └─ WebScreen          ├─ WebSpeaker         ├─ Bell
 ├─ Moon                                   └─ Silent             ├─ Whoosh
 └─ Comet                                                        └─ Boom

Game       clicks, throws, camera       Painter    spheres, glows, trails, text
Universe   owns all bodies, gravity     Surface    planet colours from Perlin noise
App        the Windows window           Vec3T<T>   3D vector
```

## OOP topics

| Topic | Where |
|---|---|
| Abstract class, pure virtual functions | `Body::draw() = 0`, `Body::save() = 0` in `body.h`; `Sound::at() = 0` in `sound.h` |
| Inheritance | `Star`, `Planet`, `Moon`, `Comet` from `Body` |
| Run-time polymorphism | `Universe::draw()` loops over `vector<Body*>` and each body draws itself |
| Abstract class as an interface | `Screen` and `Speaker`: `Game` never knows if it is on Windows or the web |
| Composition | `Game` has a `Universe` and a `Painter` |
| Overriding a default | `Moon` overrides `kick()` and `drift()` to follow its planet |
| Virtual destructor | `~Body()`; `Universe::clear()` deletes through base pointers |
| Operator overloading, friend functions | `Vec3T`: `+ - * / +=`, and `<<` `>>` as friends |
| Class template | `Vec3T<T>` in `vec3.h` |
| Function overloading | `Painter::text()` for the screen and for 3D |
| File handling | `Universe::load()` with `ifstream`, `save()` with `ofstream` |
| Encapsulation, static members | private data with getters; `Body::nextId` counts bodies |

## Physics

- Every mass pulls every other: `a = G * m / r^2`
- Speed for a round orbit: `v = sqrt(G * M / r)`
- Movement uses the leapfrog method, which keeps orbits closed
- Sizes and distances are squeezed to fit the screen. Because of that, a moon feels only its own planet

## Sound

Each planet rings a bell when it finishes a trip around the Sun: high notes near the Sun, low notes far away. Throws whoosh and crashes boom.

To hear your own music on Windows, put a `music.wav` (16 bit, mono, 24000 Hz) next to the program.
