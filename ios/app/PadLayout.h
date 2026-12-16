#pragma once
#include "mobile_input.h"
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace army::ios {
constexpr int Move = -1, Look = -2, Cross = -3, Gear = -4;
using Finger = std::uintptr_t;
struct Zone {
    int id;
    const char* label;
    float x, y, r;
    Finger owner = 0;
    float dx = 0, dy = 0;
    float distance(float a, float b) const { return std::hypot(x-a, y-b) / r; }
    void axis(float a, float b) {
        dx = (a-x) / (r*.74f);
        dy = (b-y) / (r*.74f);
        const float norm = std::hypot(dx, dy);
        if (norm < .12f) dx = dy = 0;
        else if (norm > 1) { dx /= norm; dy /= norm; }
    }
};

struct PadLayout {
    std::vector<Zone> zones;
    std::map<int, std::pair<float, float>> positions;
    float width = 0, height = 0, unit = 0;
    static std::string key(bool modern, float w, float h) {
        return std::string("touch_layout_") + (modern ? "modern" : "classic") + (w > h * 1.5f ? "_wide" : "_compact");
    }
    void place(Zone& z, float x, float y) const {
        z.x = std::clamp(x, z.r, width-z.r);
        z.y = std::clamp(y, z.r, height-z.r);
    }
    void configure(float w, float h, bool enabled, bool modern, int size, const std::string& raw) {
        zones.clear();
        positions.clear();
        width = w; height = h;
        if (!(w > 0 && h > 0)) return;
        std::istringstream stream(raw);
        std::string item;
        while (std::getline(stream, item, '|')) {
            int id;
            float x, y;
            char extra;
            if (std::sscanf(item.c_str(), "%d,%f,%f%c", &id, &x, &y, &extra) == 3 &&
                id >= Gear && id <= 11 && x >= 0 && x <= 1 && y >= 0 && y <= 1)
                positions[id] = {x, y};
        }
        const float u = unit = std::min(h, w/1.78f);
        auto add = [&](int id, const char *text, float x, float y, float radius) {
            const float scale = id == Gear ? 1.f : std::clamp(size,80,115) * .01f;
            Zone z{id,text,x,y,radius*u*scale};
            if (auto it = positions.find(id); it != positions.end()) {
                x = w*it->second.first; y = h*it->second.second;
            }
            place(z, x, y);
            zones.push_back(z);
        };
        add(Gear, "", w*.5f + .292f*u,.087f*u,.058f);
        if (!enabled) return;
        add(4,"START", w*.5f - .292f*u,.087f*u,.067f);
        add(9,modern?"LT":"L", .145f*u,.122f*u,.083f);
        add(10,modern?"RT":"R",w-.145f*u,.122f*u,.083f);
        if (modern) add(11,"RB",w-.145f*u,.329f*u,.075f);
        add(Move,"",.218f*u,h-.230f*u,.163f);
        add(Cross,"",.218f*u,h-.613f*u,.143f);
        const float fx=w-.249f*u, fy=h-.285f*u, gap=.149f*u;
        add(0,"A",fx,fy+gap,.080f);
        add(1,"B",fx+gap,fy,.080f);
        add(2,"X",fx-gap,fy,.080f);
        add(3,"Y",fx,fy-gap,.080f);
        if (modern) add(Look,"",w-.698f*u,h-.230f*u,.150f);
    }
    Zone* hit(float x, float y) {
        Zone* best = nullptr;
        float distance = 1.24f;
        for (auto& z : zones) {
            const float d = z.distance(x,y);
            if (!z.owner && d < distance) { best = &z; distance = d; }
        }
        return best;
    }
    bool commit(const Zone& z) {
        for (const auto& other : zones)
            if (z.id != other.id && std::hypot(z.x-other.x,z.y-other.y) < .8f*(z.r+other.r))
                return false;
        positions[z.id] = {z.x/width,z.y/height};
        return true;
    }
    std::string encode() const {
        std::string s;
        for (auto [id, point] : positions) {
            if (!s.empty()) s += '|';
            s += std::to_string(id) + "," + std::to_string(point.first) + "," + std::to_string(point.second);
        }
        return s.empty() ? "default" : s;
    }
    void clear() {
        for (auto& z:zones) { z.owner = 0; z.dx = z.dy = 0; }
        mobile::touch.reset();
    }
    void send() const {
        unsigned mask = 0;
        float x=0, y=0, rx=0, ry=0;
        for (const auto& z:zones) {
            if (!z.owner) continue;
            if (z.id >= 0) mask |= 1u << z.id;
            if (z.id == Move) { x=z.dx; y=z.dy; }
            if (z.id == Look) { rx=z.dx*std::abs(z.dx); ry=z.dy*std::abs(z.dy); }
            if (z.id == Cross) {
                if (z.dy < -.32f) mask |= 1u<<5;
                if (z.dy >  .32f) mask |= 1u<<6;
                if (z.dx < -.32f) mask |= 1u<<7;
                if (z.dx >  .32f) mask |= 1u<<8;
            }
        }
        mobile::touch.update(mask,x,y,rx,ry);
    }
};
}
