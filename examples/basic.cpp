// Prints a few tweens frame by frame. Build with the CMake project or:
//   c++ -std=c++17 -Iinclude examples/basic.cpp -o basic
#include <ptween/ptween.hpp>

#include <cstdio>

struct Vec2 {
    float x = 0, y = 0;
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};

int main() {
    ptween::Engine engine;

    float alpha = 0.0f;
    Vec2 position;

    // Fade in, then slide with a bounce, then fade halfway out and back twice.
    engine.tween(alpha)
        .to(1.0f)
        .duration(0.5f)
        .ease(ptween::ease::outQuad)
        .then(position)
        .to(Vec2{100.0f, 40.0f})
        .duration(1.0f)
        .ease(ptween::ease::outBounce)
        .then(alpha)
        .to(0.5f)
        .duration(0.25f)
        .repeat(3)
        .yoyo()
        .start();

    // Meanwhile, a coin arcs up and over to the score counter, facing where it goes.
    Vec2 coin{0.0f, 0.0f};
    float coinAngle = 0.0f;
    ptween::Path<Vec2> arc(coin);
    arc.curveTo({20.0f, -60.0f}, {80.0f, -60.0f}, {100.0f, 0.0f});
    engine.tween(coin).along(arc).duration(1.0f).ease(ptween::ease::inOutSine)
        .orientDegrees(coinAngle)
        .onComplete([] { std::puts("done"); })
        .start();

    const float frame = 1.0f / 10.0f;
    for (int i = 0; !engine.empty(); ++i) {
        engine.update(frame);
        std::printf("t=%.1fs  alpha=%.3f  position=(%5.1f, %4.1f)  coin=(%5.1f, %5.1f) facing %4.0f deg\n",
                    static_cast<double>(frame) * (i + 1), static_cast<double>(alpha),
                    static_cast<double>(position.x), static_cast<double>(position.y),
                    static_cast<double>(coin.x), static_cast<double>(coin.y),
                    static_cast<double>(coinAngle));
    }
}
