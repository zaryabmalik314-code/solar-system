# Solar System

A 3D solar system in C++ that runs on real gravity. Throw in your own planets and see if they orbit, crash or fly away.

Zaryab Malik, Roll No. 069, BS-CMAI, Lahore Garrison University.

![The system with a thrown-in purple planet](pictures/system.png)

![Saturn](pictures/saturn.png)

## Run

```powershell
.\build.ps1
```

Needs only g++ on Windows. No extra library: it uses OpenGL, which comes with Windows. All planet pictures are made by the code.

## Controls

| Do this | To |
|---|---|
| Drag with left mouse | Throw a planet. The dotted line shows where it will go |
| 1, 2, 3 | Choose rocky planet, gas giant or comet |
| Click a planet | Visit it. Esc goes back |
| Drag with right mouse, scroll | Turn, zoom |
| Space, Up, Down | Pause, faster, slower |
| S, L, R | Save, load, restart |
| N | Names on or off |

## Classes

```
Body (abstract)          Universe   owns all bodies, gravity, crashes, files
 ├─ Star                 Painter    all OpenGL drawing
 ├─ Planet               Surface    planet colours from Perlin noise
 ├─ Moon                 App        window, mouse, keyboard
 └─ Comet                Vec3T<T>   3D vector
```

## OOP topics

| Topic | Where |
|---|---|
| Abstract class, pure virtual functions | `Body::draw() = 0`, `Body::save() = 0` in `body.h` |
| Inheritance | `Star`, `Planet`, `Moon`, `Comet` from `Body` |
| Run-time polymorphism | `Universe::draw()` loops over `vector<Body*>` and each body draws itself |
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
