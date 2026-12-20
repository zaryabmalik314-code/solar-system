// vec3.h - a point, speed or direction in 3D space.
// OOP topics: class template, operator overloading, friend function.
#pragma once

#include <cmath>
#include <iostream>

template <class T>
class Vec3T {
public:
    T x, y, z;

    Vec3T() : x(0), y(0), z(0) {}
    Vec3T(T x, T y, T z) : x(x), y(y), z(z) {}

    // member operators: the left operand is *this
    Vec3T operator+(const Vec3T& b) const { return Vec3T(x + b.x, y + b.y, z + b.z); }
    Vec3T operator-(const Vec3T& b) const { return Vec3T(x - b.x, y - b.y, z - b.z); }
    Vec3T operator*(T k) const { return Vec3T(x * k, y * k, z * k); }
    Vec3T operator/(T k) const { return Vec3T(x / k, y / k, z / k); }
    Vec3T& operator+=(const Vec3T& b) { x += b.x; y += b.y; z += b.z; return *this; }

    T dot(const Vec3T& b) const { return x * b.x + y * b.y + z * b.z; }
    T length() const { return std::sqrt(dot(*this)); }
    Vec3T unit() const { T n = length(); return n > 0 ? *this / n : Vec3T(); }

    // friend functions: the left operand is a stream, so these cannot be members
    friend std::ostream& operator<<(std::ostream& out, const Vec3T& v) {
        return out << v.x << ' ' << v.y << ' ' << v.z;
    }
    friend std::istream& operator>>(std::istream& in, Vec3T& v) {
        return in >> v.x >> v.y >> v.z;
    }
};

typedef Vec3T<double> Vec3;
typedef Vec3T<double> Colour;   // red, green, blue from 0 to 1
