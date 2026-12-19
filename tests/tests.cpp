// pTween tests. No dependencies: build and run, exit code 0 means pass.
#include <ptween/ptween.hpp>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

struct TestCase {
    const char* name;
    void (*fn)();
};
std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}
struct Register {
    Register(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

#define TEST(name)                                                                                 \
    static void name();                                                                            \
    static Register register_##name(#name, name);                                                  \
    static void name()

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(cond)) {                                                                             \
            ++g_failures;                                                                          \
            std::printf("  %s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond);                 \
        }                                                                                          \
    } while (0)

#define CHECK_NEAR(a, b)                                                                           \
    do {                                                                                           \
        ++g_checks;                                                                                \
        const double va = (a), vb = (b);                                                           \
        if (!(std::fabs(va - vb) < 1e-4)) {                                                        \
            ++g_failures;                                                                          \
            std::printf("  %s:%d: %s == %g, expected %g\n", __FILE__, __LINE__, #a, va, vb);       \
        }                                                                                          \
    } while (0)

struct Vec2 {
    float x = 0, y = 0;
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};

using namespace ptween;

// --- Easing ---------------------------------------------------------------

TEST(every_ease_starts_at_0_and_ends_at_1) {
    const Ease all[] = {ease::linear,    ease::inQuad,     ease::outQuad,    ease::inOutQuad,
                        ease::inCubic,   ease::outCubic,   ease::inOutCubic, ease::inQuart,
                        ease::outQuart,  ease::inOutQuart, ease::inQuint,    ease::outQuint,
                        ease::inOutQuint, ease::inSine,    ease::outSine,    ease::inOutSine,
                        ease::inExpo,    ease::outExpo,    ease::inOutExpo,  ease::inCirc,
                        ease::outCirc,   ease::inOutCirc,  ease::inBack,     ease::outBack,
                        ease::inOutBack, ease::inElastic,  ease::outElastic, ease::inOutElastic,
                        ease::inBounce,  ease::outBounce,  ease::inOutBounce};
    for (const Ease& e : all) {
        CHECK_NEAR(e(0.0f), 0.0f);
        CHECK_NEAR(e(1.0f), 1.0f);
        for (int i = 0; i <= 100; ++i) CHECK(std::isfinite(e(static_cast<float>(i) / 100.0f)));
    }
}

TEST(ease_reference_values) {
    CHECK_NEAR(ease::inCubic(0.5f), 0.125f);
    CHECK_NEAR(ease::outCubic(0.5f), 0.875f);
    CHECK_NEAR(ease::inOutQuart(0.5f), 0.5f);
    CHECK_NEAR(ease::inSine(0.5f), 1.0f - std::sqrt(0.5f));
    CHECK_NEAR(ease::inCirc(0.5f), 1.0f - std::sqrt(0.75f));
    CHECK_NEAR(ease::outBounce(0.5f), 0.765625f);
    CHECK_NEAR(ease::inBack(0.5f), -0.0876975f);
    CHECK_NEAR(ease::outElastic(0.5f), 1.015625f);
    CHECK_NEAR(ease::inOutElastic(0.25f), 0.0119694f);
}

TEST(in_and_out_are_mirror_images) {
    const std::pair<Ease, Ease> pairs[] = {{ease::inCubic, ease::outCubic},
                                           {ease::inExpo, ease::outExpo},
                                           {ease::inBack, ease::outBack},
                                           {ease::inBounce, ease::outBounce},
                                           {ease::inElastic, ease::outElastic}};
    for (const auto& p : pairs)
        for (int i = 1; i < 10; ++i) {
            const float t = static_cast<float>(i) / 10.0f;
            CHECK_NEAR(p.first(t), 1.0f - p.second(1.0f - t));
        }
}

// --- Basics ---------------------------------------------------------------

TEST(linear_tween_reaches_exact_end) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(10.0f).duration(2.0f).start();
    engine.update(0.5f);
    CHECK_NEAR(x, 2.5f);
    engine.update(1.0f);
    CHECK_NEAR(x, 7.5f);
    engine.update(5.0f);
    CHECK(x == 10.0f);
    CHECK(engine.empty());
}

TEST(expo_tween_starts_and_ends_exactly) {
    Engine engine;
    float x = -1;
    engine.tween(x).from(0.0f).to(100.0f).ease(ease::inOutExpo).start();
    engine.update(0.0f);
    CHECK(x == 0.0f);
    engine.update(1.0f);
    CHECK(x == 100.0f);
}

TEST(from_defaults_to_value_when_tween_begins) {
    Engine engine;
    float x = 3;
    auto h = engine.tween(x).to(5.0f).delay(1.0f).start();
    x = 4; // changed before the tween begins
    engine.update(1.0f);
    CHECK_NEAR(x, 4.0f);
    engine.update(0.5f);
    CHECK_NEAR(x, 4.5f);
    CHECK(h.isActive());
}

TEST(delay_postpones_the_start) {
    Engine engine;
    float x = 0;
    int starts = 0;
    engine.tween(x).from(0.0f).to(10.0f).delay(2.0f).onStart([&] { ++starts; }).start();
    engine.update(1.0f);
    CHECK(starts == 0);
    CHECK(x == 0.0f);
    engine.update(1.5f); // 0.5s into the tween
    CHECK(starts == 1);
    CHECK_NEAR(x, 5.0f);
}

TEST(long_frame_carries_over_into_next_tween) {
    Engine engine;
    float x = 0, y = 0;
    engine.tween(x).to(10.0f).duration(1.0f).then(y).to(10.0f).duration(1.0f).start();
    engine.update(1.25f);
    CHECK(x == 10.0f);
    CHECK_NEAR(y, 2.5f);
}

TEST(zero_duration_jumps_to_end) {
    Engine engine;
    float x = 0;
    int completes = 0;
    engine.tween(x).to(7.0f).duration(0.0f).onComplete([&] { ++completes; }).start();
    engine.update(0.0f);
    CHECK(x == 7.0f);
    CHECK(completes == 1);
    CHECK(engine.empty());
}

TEST(nothing_runs_until_start) {
    Engine engine;
    float x = 0;
    auto builder = engine.tween(x).to(10.0f);
    engine.update(1.0f);
    CHECK(x == 0.0f);
    CHECK(engine.empty());
    builder.start();
    builder.start(); // a builder can start any number of tweens
    CHECK(engine.size() == 2);
}

TEST(callbacks_fire_in_order_and_once) {
    Engine engine;
    float x = 0;
    std::string log;
    engine.tween(x)
        .to(1.0f)
        .duration(1.0f)
        .onStart([&] { log += 'S'; })
        .onUpdate([&] { log += 'u'; })
        .onComplete([&] { log += 'C'; })
        .start();
    for (int i = 0; i < 6; ++i) engine.update(0.25f);
    CHECK(log == "SuuuuC");
}

// --- Repeat and yoyo -------------------------------------------------------

TEST(repeat_plays_again_from_the_start) {
    Engine engine;
    float x = 0;
    engine.tween(x).from(0.0f).to(10.0f).repeat(2).start();
    engine.update(1.5f);
    CHECK_NEAR(x, 5.0f);
    engine.update(1.0f);
    CHECK_NEAR(x, 5.0f);
    CHECK(engine.size() == 1);
    engine.update(1.0f);
    CHECK(x == 10.0f);
    CHECK(engine.empty());
}

TEST(yoyo_returns_to_start) {
    Engine engine;
    float x = 0;
    engine.tween(x).from(0.0f).to(10.0f).repeat(1).yoyo().start();
    engine.update(1.25f);
    CHECK_NEAR(x, 7.5f);
    engine.update(1.0f);
    CHECK(x == 0.0f);
    CHECK(engine.empty());
}

TEST(infinite_repeat_survives_huge_frame) {
    Engine engine;
    float x = 0;
    auto h = engine.tween(x).from(0.0f).to(10.0f).duration(0.001f).repeat(infinite).yoyo().start();
    engine.update(1.0e6f); // must not spin for a billion iterations
    CHECK(h.isActive());
    CHECK(x >= 0.0f && x <= 10.0f);
}

TEST(infinite_repeat_with_zero_duration_does_not_hang) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(1.0f).duration(0.0f).repeat(infinite).start();
    engine.update(1.0f);
    CHECK(x == 1.0f);
    CHECK(engine.empty());
}

// --- Chains ---------------------------------------------------------------

TEST(chain_continues_from_current_value) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(10.0f).then(x).to(0.0f).start();
    engine.update(1.0f);
    CHECK(x == 10.0f);
    engine.update(0.5f);
    CHECK_NEAR(x, 5.0f);
    engine.update(0.5f);
    CHECK(x == 0.0f);
    CHECK(engine.empty());
}

TEST(chain_of_different_types) {
    Engine engine;
    float alpha = 0;
    Vec2 pos;
    int score = 0;
    engine.tween(alpha).to(1.0f).then(pos).to(Vec2{4, 8}).then(score).to(100).start();
    engine.update(1.5f);
    CHECK(alpha == 1.0f);
    CHECK_NEAR(pos.x, 2.0f);
    CHECK_NEAR(pos.y, 4.0f);
    engine.update(1.25f);
    CHECK(score == 75);
}

TEST(handle_controls_the_whole_chain) {
    Engine engine;
    float x = 0, y = 0;
    auto h = engine.tween(x).to(1.0f).then(y).to(1.0f).start();
    engine.update(1.5f);
    h.pause();
    engine.update(10.0f);
    CHECK_NEAR(y, 0.5f);
    h.resume();
    engine.update(0.25f);
    CHECK_NEAR(y, 0.75f);
    h.stop();
    engine.update(1.0f);
    CHECK_NEAR(y, 0.75f);
    CHECK(!h.isActive());
}

// --- Handles and lifetime --------------------------------------------------

TEST(handle_is_safe_after_tween_ends) {
    Engine engine;
    float x = 0;
    auto h = engine.tween(x).to(1.0f).start();
    CHECK(h.isActive());
    engine.update(2.0f);
    CHECK(!h.isActive());
    h.pause();
    h.resume();
    h.stop();
    CHECK(!h);
}

TEST(handle_is_safe_after_engine_is_destroyed) {
    Handle h;
    float x = 0;
    {
        Engine engine;
        h = engine.tween(x).to(1.0f).start();
    }
    CHECK(!h.isActive());
    h.stop();
    Handle empty;
    CHECK(!empty.isActive());
}

TEST(builder_outliving_engine_starts_nothing) {
    float x = 0;
    std::optional<TweenBuilder<float>> builder;
    {
        Engine engine;
        builder.emplace(engine.tween(x).to(1.0f));
    }
    CHECK(!builder->start().isActive());
}

TEST(pause_resume_all) {
    Engine engine;
    float x = 0, y = 0;
    engine.tween(x).to(1.0f).start();
    engine.tween(y).to(1.0f).start();
    engine.update(0.5f);
    engine.pauseAll();
    engine.update(5.0f);
    CHECK_NEAR(x, 0.5f);
    CHECK_NEAR(y, 0.5f);
    engine.resumeAll();
    engine.update(0.25f);
    CHECK_NEAR(x, 0.75f);
}

TEST(clear_removes_everything) {
    Engine engine;
    float v[10] = {};
    for (float& f : v) engine.tween(f).to(1.0f).start();
    CHECK(engine.size() == 10);
    engine.clear();
    CHECK(engine.empty());
    engine.update(0.5f);
    for (float f : v) CHECK(f == 0.0f);
}

TEST(tweens_ending_in_the_same_frame_all_finish) {
    Engine engine;
    float a = 0, b = 0, c = 0;
    engine.tween(a).to(10.0f).start();
    engine.tween(b).to(10.0f).start();
    engine.tween(c).to(10.0f).start();
    engine.update(0.5f);
    engine.update(1.0f);
    CHECK(a == 10.0f && b == 10.0f && c == 10.0f);
    CHECK(engine.empty());
}

// --- Changing tweens from inside callbacks ----------------------------------

TEST(clear_from_a_callback) {
    Engine engine;
    float x = 0, y = 0;
    int updatesAfterClear = 0;
    bool cleared = false;
    engine.tween(x).to(1.0f).onUpdate([&] {
        engine.clear();
        cleared = true;
    }).start();
    engine.tween(y).to(1.0f).onUpdate([&] { if (cleared) ++updatesAfterClear; }).start();
    engine.update(0.5f);
    CHECK(engine.empty());
    CHECK(updatesAfterClear == 0);
    CHECK(y == 0.0f);
}

TEST(stop_self_from_a_callback) {
    Engine engine;
    float x = 0;
    int completes = 0;
    Handle h;
    h = engine.tween(x).to(1.0f).onUpdate([&] { h.stop(); }).onComplete([&] { ++completes; }).start();
    engine.update(2.0f);
    CHECK(completes == 0);
    CHECK(!h.isActive());
}

TEST(start_a_tween_from_a_callback) {
    Engine engine;
    float x = 0, y = 0;
    engine.tween(x).to(1.0f).onComplete([&] { engine.tween(y).to(1.0f).start(); }).start();
    engine.update(1.0f);
    CHECK(x == 1.0f);
    CHECK(y == 0.0f); // begins on the next update
    CHECK(engine.size() == 1);
    engine.update(0.5f);
    CHECK_NEAR(y, 0.5f);
}

TEST(update_from_a_callback_is_ignored) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(1.0f).onUpdate([&] { engine.update(100.0f); }).start();
    engine.update(0.5f);
    CHECK_NEAR(x, 0.5f);
}

TEST(pause_from_on_complete_holds_the_chain) {
    Engine engine;
    float x = 0, y = 0;
    Handle h;
    h = engine.tween(x).to(1.0f).onComplete([&] { h.pause(); }).then(y).to(1.0f).start();
    engine.update(3.0f);
    CHECK(x == 1.0f);
    CHECK(y == 0.0f);
    h.resume();
    engine.update(0.5f);
    CHECK_NEAR(y, 0.5f);
}

// --- Other value types and setters -----------------------------------------

TEST(setter_tween) {
    Engine engine;
    std::vector<double> seen;
    engine.tween<double>([&](const double& v) { seen.push_back(v); }).from(1.0).to(3.0).start();
    engine.update(0.5f);
    engine.update(0.5f);
    CHECK(seen.size() == 3); // start value, midpoint, end value
    CHECK_NEAR(seen[0], 1.0);
    CHECK_NEAR(seen[1], 2.0);
    CHECK_NEAR(seen[2], 3.0);
}

TEST(int_tween_rounds) {
    Engine engine;
    int n = 0;
    engine.tween(n).to(10).start();
    engine.update(0.56f);
    CHECK(n == 6);
}

TEST(bad_input_is_harmless) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(1.0f).duration(-5.0f).delay(-1.0f).ease(nullptr).repeat(-7).start();
    engine.update(-1.0f);
    engine.update(std::nanf(""));
    engine.update(1.0f);
    CHECK(x == 1.0f);
    CHECK(engine.empty());
}

} // namespace

int main() {
    for (const TestCase& t : registry()) {
        const int before = g_failures;
        t.fn();
        std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", t.name);
    }
    std::printf("\n%zu tests, %d checks, %d failed\n", registry().size(), g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
