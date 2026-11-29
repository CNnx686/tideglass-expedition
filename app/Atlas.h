#pragma once

#include "cocos2d.h"
#include <initializer_list>

namespace atlas {
constexpr float Width = 1200;
constexpr float Height = 740;
using Ink = cocos2d::Color4F;
inline Ink rgb(unsigned color) {
    return Ink(((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f, (color & 255) / 255.f,
               1);
}
const Ink sea = rgb(0x0b2029), deep = rgb(0x091a21), panel = rgb(0x132e37), line = rgb(0x34515a),
          mint = rgb(0x8de2cc), gold = rgb(0xefb879), paper = rgb(0xf1eddb), dim = rgb(0xa6bcb8),
          violet = rgb(0xc6adf0), red = rgb(0xed9f8e);
enum class Mark { Tower, Ship, Crab, Shield, Phial, Spear, Wave };

class Atlas {
   public:
    cocos2d::DrawNode* node = nullptr;
    void box(float x, float y, float w, float h, Ink color) const;
    void stroke(float x, float y, float u, float v, Ink color, float thickness = 1) const;
    void disc(float x, float y, float radius, Ink color) const;
    void ring(float x, float y, float radius, Ink color) const;
    void outline(float x, float y, float w, float h, Ink color) const;
    void chart(float x, float y, float w, float h) const;
    void symbol(Mark mark, float x, float y, float scale, Ink accent) const;
};
}  // namespace atlas
