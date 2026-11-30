#include "Atlas.h"
#include <cmath>
#include <vector>

namespace atlas {
using cocos2d::Vec2;
static Vec2 point(float x, float y) { return {x, Height - y}; }

void Atlas::box(float x, float y, float w, float h, Ink c) const {
    node->drawSolidRect(point(x, y + h), point(x + w, y), c);
}
void Atlas::stroke(float x, float y, float u, float v, Ink c, float weight) const {
    node->drawSegment(point(x, y), point(u, v), weight * .5f, c);
}
void Atlas::disc(float x, float y, float r, Ink c) const {
    node->drawSolidCircle(point(x, y), r, 0, 48, c);
}
void Atlas::ring(float x, float y, float r, Ink c) const {
    node->drawCircle(point(x, y), r, 0, 96, false, c);
}
void Atlas::outline(float x, float y, float w, float h, Ink c) const {
    node->drawRect(point(x, y + h), point(x + w, y), c);
}

void Atlas::chart(float x, float y, float w, float h) const {
    box(x, y, w, h, deep);
    for (float i = 24; i < w; i += 40) stroke(x + i, y, x + i, y + h, rgb(0x18323a));
    for (float j = 20; j < h; j += 40) stroke(x, y + j, x + w, y + j, rgb(0x18323a));
    for (int band = 0; band < 7; ++band) {
        float last = 0;
        for (int i = 0; i <= 80; ++i) {
            float t = i / 80.f;
            float v = y + h * (.70f + .032f * band + .043f * std::sin(9 * t + band * .23f) +
                               .02f * std::cos(21 * t + band * .1f));
            if (i) stroke(x + w * (i - 1) / 80.f, last, x + w * t, v, rgb(0x24505a));
            last = v;
        }
    }
    outline(x, y, w, h, line);
}

void Atlas::symbol(Mark mark, float x, float y, float s, Ink a) const {
    auto poly = [&](std::initializer_list<Vec2> local, Ink c) {
        std::vector<Vec2> pts;
        for (auto p : local) pts.push_back(point(x + s * p.x, y + s * p.y));
        node->drawSolidPoly(pts.data(), static_cast<unsigned>(pts.size()), c);
    };
    auto pen = [&](float x1, float y1, float x2, float y2, Ink c, float n = 2) {
        stroke(x + s * x1, y + s * y1, x + s * x2, y + s * y2, c, s * n);
    };
    auto dot = [&](float u, float v, float r, Ink c) { disc(x + s * u, y + s * v, r * s, c); };
    const Ink shade = rgb(0x36747b), shadow = rgb(0x20464e);
    switch (mark) {
        case Mark::Tower:
            poly({{-73, 51}, {-42, 34}, {-10, 28}, {13, 30}, {48, 39}, {78, 52}}, shade);
            poly({{-23, 34}, {-12, -39}, {11, -39}, {24, 34}}, paper);
            poly({{2, 34}, {5, -39}, {11, -39}, {24, 34}}, shade);
            poly({{-16, -12}, {15, -19}, {17, -6}, {-18, 2}}, a);
            poly({{-16, -35}, {-16, -53}, {16, -53}, {16, -35}}, shadow);
            dot(0, -45, 7, gold);
            pen(-18, -35, 18, -35, a, 3);
            poly({{-21, -55}, {0, -69}, {21, -55}}, a);
            pen(0, -68, 0, -78, gold);
            pen(-54, 54, 58, 54, a);
            pen(-31, 60, 37, 60, shade);
            break;
        case Mark::Ship:
            poly({{-64, 17}, {-42, 40}, {27, 43}, {64, 15}}, shade);
            poly({{-54, 15}, {4, 22}, {61, 13}, {28, 30}, {-36, 27}}, a);
            pen(-2, -60, -2, 16, paper, 3);
            poly({{-6, -53}, {-8, 8}, {-50, 8}}, paper);
            poly({{4, -45}, {41, 5}, {5, 8}}, a);
            pen(-51, 47, 41, 48, shade);
            break;
        case Mark::Crab:
            for (int sign : {-1, 1}) {
                for (int i = 0; i < 3; i++) {
                    pen(sign * 24, 6 + i * 7, sign * (48 + i * 5), i * 10, shade, 5);
                    pen(sign * (48 + i * 5), i * 10, sign * (61 + i * 5), 12 + i * 10, a, 3);
                }
                poly({{sign * 25.f, 0},
                      {sign * 56.f, -7},
                      {sign * 66.f, -36},
                      {sign * 50.f, -27},
                      {sign * 48.f, -42},
                      {sign * 35.f, -22}},
                     a);
            }
            poly({{-41, -3}, {-25, -24}, {13, -30}, {39, -7}, {30, 20}, {-20, 25}}, shade);
            poly({{-26, -14}, {13, -25}, {28, -9}, {-8, 6}}, a);
            dot(-12, -6, 3, gold);
            dot(16, -8, 3, gold);
            break;
        case Mark::Shield:
            poly({{0, -53},
                  {44, -35},
                  {36, 12},
                  {17, 37},
                  {0, 51},
                  {-17, 37},
                  {-36, 12},
                  {-44, -35}},
                 a);
            poly({{0, -43}, {33, -29}, {26, 10}, {0, 39}, {-26, 10}, {-33, -29}}, shadow);
            poly({{0, -27}, {13, 0}, {0, 24}, {-13, 0}}, a);
            break;
        case Mark::Phial:
            poly({{-11, -51},
                  {11, -51},
                  {11, -20},
                  {34, 25},
                  {29, 40},
                  {-28, 40},
                  {-34, 25},
                  {-11, -20}},
                 a);
            poly({{-7, -43}, {7, -43}, {7, -18}, {26, 22}, {-26, 22}, {-7, -18}}, shadow);
            dot(2, 11, 4, a);
            dot(-5, -3, 2, a);
            pen(-16, -51, 16, -51, paper, 4);
            break;
        case Mark::Spear:
            pen(-29, 42, 23, -31, a, 6);
            poly({{9, -25}, {35, -47}, {30, -13}, {22, -22}}, paper);
            pen(-19, 33, -30, 31, a, 3);
            pen(-13, 25, -24, 23, a, 3);
            break;
        case Mark::Wave:
            for (int j = 0; j < 3; j++) {
                for (int i = 1; i <= 24; i++) {
                    const float t = (i - 1) / 24.f, u = i / 24.f;
                    pen(-40 + 80 * t, -18 + j * 16 + 8 * std::sin(t * 6.28f), -40 + 80 * u,
                        -18 + j * 16 + 8 * std::sin(u * 6.28f), j == 1 ? paper : a, 4);
                }
            }
            break;
    }
}
}  // namespace atlas
