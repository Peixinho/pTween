// pTween tests. No dependencies: build and run, exit code 0 means pass.
#include <ptween/ptween.hpp>

#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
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

// --- Overwrite ---------------------------------------------------------------

TEST(overwrite_stops_older_tweens_of_the_same_variable) {
    Engine engine;
    float scale = 1.0f, other = 0.0f;
    int oldCompletes = 0;
    auto hoverIn = engine.tween(scale).to(1.2f).onComplete([&] { ++oldCompletes; }).start();
    auto unrelated = engine.tween(other).to(1.0f).start();
    engine.update(0.5f);
    auto hoverOut = engine.tween(scale).to(1.0f).duration(0.5f).overwrite().start();
    CHECK(!hoverIn.isActive());
    CHECK(unrelated.isActive());
    CHECK(hoverOut.isActive());
    engine.update(0.25f);
    CHECK_NEAR(scale, 1.05f); // halfway from 1.1 back to 1.0, no fighting
    engine.update(1.0f);
    CHECK(scale == 1.0f);
    CHECK(oldCompletes == 0);
}

TEST(without_overwrite_tweens_stack) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(1.0f).start();
    engine.tween(x).to(2.0f).start();
    CHECK(engine.size() == 2);
}

TEST(overwrite_from_inside_the_overwritten_tweens_callback) {
    Engine engine;
    float x = 0;
    int updates = 0;
    engine.tween(x).to(1.0f).onUpdate([&] {
        if (++updates == 1) engine.tween(x).to(-1.0f).overwrite().start();
    }).start();
    engine.update(0.5f);
    engine.update(0.5f);
    CHECK(updates == 1);
    CHECK_NEAR(x, -0.25f); // new tween: 0.5 -> -1 over 1s, half a second in
}

TEST(stop_tweens_of_and_is_tweening) {
    Engine engine;
    float x = 0, y = 0;
    engine.tween(x).to(1.0f).then(y).to(1.0f).start();
    engine.tween(y).to(5.0f).start();
    CHECK(engine.isTweening(x));
    CHECK(engine.isTweening(y));
    engine.stopTweensOf(x); // stops the chain that touches x
    CHECK(!engine.isTweening(x));
    CHECK(engine.isTweening(y));
    CHECK(engine.size() == 1);
}

// --- Time scale --------------------------------------------------------------

TEST(engine_time_scale) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(10.0f).start();
    engine.setTimeScale(0.5f);
    engine.update(1.0f);
    CHECK_NEAR(x, 5.0f);
    engine.setTimeScale(0.0f);
    engine.update(1.0f);
    CHECK_NEAR(x, 5.0f);
    engine.setTimeScale(-3.0f); // treated as 0
    CHECK(engine.timeScale() == 0.0f);
    engine.setTimeScale(2.0f);
    engine.update(0.25f);
    CHECK_NEAR(x, 10.0f);
}

TEST(handle_time_scale) {
    Engine engine;
    float slow = 0, normal = 0;
    auto h = engine.tween(slow).to(10.0f).start();
    engine.tween(normal).to(10.0f).start();
    h.setTimeScale(0.25f);
    CHECK(h.timeScale() == 0.25f);
    engine.update(0.8f);
    CHECK_NEAR(slow, 2.0f);
    CHECK_NEAR(normal, 8.0f);
}

TEST(separate_engines_for_game_and_ui) {
    Engine game, ui;
    float enemy = 0, menu = 0;
    game.tween(enemy).to(1.0f).start();
    ui.tween(menu).to(1.0f).start();
    game.setTimeScale(0.0f); // game paused, menu still animates
    game.update(0.5f);
    ui.update(0.5f);
    CHECK(enemy == 0.0f);
    CHECK_NEAR(menu, 0.5f);
}

// --- Finish and seek ---------------------------------------------------------

TEST(finish_jumps_to_end_and_fires_callbacks) {
    Engine engine;
    float x = 0, y = 0;
    std::string log;
    auto h = engine.tween(x).to(10.0f).onComplete([&] { log += "x"; })
                 .then(y).to(5.0f).delay(3.0f).onStart([&] { log += "S"; })
                 .onComplete([&] { log += "y"; })
                 .start();
    engine.update(0.5f);
    h.finish();
    CHECK(x == 10.0f);
    CHECK(y == 5.0f);
    CHECK(log == "xSy");
    CHECK(!h.isActive());
    CHECK(engine.empty());
}

TEST(finish_lands_on_the_final_yoyo_value) {
    Engine engine;
    float x = 0;
    auto h = engine.tween(x).from(0.0f).to(10.0f).repeat(3).yoyo().start();
    engine.update(0.5f);
    h.finish();
    CHECK(x == 0.0f); // 4 plays, the last one backwards
}

TEST(finish_ends_an_infinite_tween) {
    Engine engine;
    float x = 0;
    auto h = engine.tween(x).from(0.0f).to(10.0f).repeat(infinite).start();
    engine.update(0.5f);
    h.finish();
    CHECK(x == 10.0f);
    CHECK(!h.isActive());
}

TEST(finish_works_while_paused_and_from_a_callback) {
    Engine engine;
    float x = 0, y = 0;
    auto h = engine.tween(x).to(1.0f).start();
    h.pause();
    h.finish();
    CHECK(x == 1.0f);
    Handle self;
    self = engine.tween(y).to(1.0f).onUpdate([&] { self.finish(); }).start();
    engine.update(0.1f);
    CHECK(y == 1.0f);
    CHECK(engine.empty());
}

TEST(seek_moves_both_ways_without_callbacks) {
    Engine engine;
    float x = 0, y = 0;
    int callbacks = 0;
    auto count = [&] { ++callbacks; };
    auto h = engine.tween(x).from(0.0f).to(10.0f).onStart(count).onUpdate(count).onComplete(count)
                 .then(y).to(10.0f).onStart(count).onUpdate(count)
                 .start();
    h.seek(1.5f);
    CHECK(x == 10.0f);
    CHECK_NEAR(y, 5.0f);
    h.seek(0.25f);
    CHECK_NEAR(x, 2.5f);
    CHECK_NEAR(y, 5.0f); // the second tween has not started again yet
    CHECK(callbacks == 0);
    engine.update(0.25f); // playback continues from the seek point
    CHECK_NEAR(x, 5.0f);
    CHECK(callbacks == 1);
}

TEST(seek_keeps_the_captured_start_value) {
    Engine engine;
    float x = 4;
    auto h = engine.tween(x).to(8.0f).start();
    engine.update(0.5f);
    CHECK_NEAR(x, 6.0f);
    h.seek(0.0f);
    CHECK_NEAR(x, 4.0f); // not 6: the start value was captured when it began
}

TEST(seek_past_the_end_finishes_silently) {
    Engine engine;
    float x = 0;
    int completes = 0;
    auto h = engine.tween(x).to(1.0f).onComplete([&] { ++completes; }).start();
    h.seek(5.0f);
    CHECK(x == 1.0f);
    CHECK(completes == 0);
    CHECK(!h.isActive());
    h.seek(0.0f); // no-op once finished
}

TEST(seek_into_a_delay_and_repeats) {
    Engine engine;
    float x = 0;
    auto h = engine.tween(x).from(0.0f).to(10.0f).delay(1.0f).repeat(infinite).yoyo().start();
    h.seek(0.5f);
    CHECK(x == 0.0f);
    h.seek(1.0f + 3.25f); // the delay, three full plays, then 0.25s into the fourth
    CHECK_NEAR(x, 7.5f);  // the fourth play runs backwards: 1 - 0.25
    CHECK(h.isActive());
}

// --- Cubic bezier ------------------------------------------------------------

TEST(cubic_bezier) {
    const Ease linear = ease::cubicBezier(0.0f, 0.0f, 1.0f, 1.0f);
    for (int i = 0; i <= 10; ++i) {
        const float t = static_cast<float>(i) / 10.0f;
        CHECK_NEAR(linear(t), t);
    }
    const Ease cssEase = ease::cubicBezier(0.25f, 0.1f, 0.25f, 1.0f);
    CHECK(cssEase(0.0f) == 0.0f);
    CHECK(cssEase(1.0f) == 1.0f);
    CHECK_NEAR(cssEase(0.5f), 0.8024034f);
    const Ease overshoot = ease::cubicBezier(0.34f, 1.56f, 0.64f, 1.0f);
    CHECK(overshoot(0.6f) > 1.0f);
    const Ease flat = ease::cubicBezier(1.0f, 0.0f, 0.0f, 1.0f); // zero slope mid-curve
    CHECK_NEAR(flat(0.5f), 0.5f);
    float prev = 0.0f;
    for (int i = 1; i <= 100; ++i) {
        const float v = flat(static_cast<float>(i) / 100.0f);
        CHECK(v >= prev - 1e-5f);
        prev = v;
    }
}

TEST(cubic_bezier_in_a_tween) {
    Engine engine;
    float x = 0;
    engine.tween(x).to(100.0f).ease(ease::cubicBezier(0.25f, 0.1f, 0.25f, 1.0f)).start();
    engine.update(0.5f);
    CHECK(std::fabs(x - 80.24034f) < 1e-2f);
}

TEST(infinite_and_huge_frame_times_are_safe) {
    Engine engine;
    float x = 0;
    engine.tween(x).from(0.0f).to(1.0f).duration(1e-6f).repeat(infinite).yoyo().start();
    engine.update(std::numeric_limits<float>::infinity());
    engine.update(std::numeric_limits<float>::max());
    engine.setTimeScale(std::numeric_limits<float>::max());
    engine.update(1.0e30f);
    CHECK(x >= 0.0f && x <= 1.0f);
    CHECK(engine.size() == 1);
}

// --- Groups ------------------------------------------------------------------

TEST(group_runs_members_in_parallel) {
    Engine engine;
    float x = 0, y = 0;
    int done = 0;
    auto h = engine.group()
                 .add(engine.tween(x).to(10.0f).duration(1.0f))
                 .add(engine.tween(y).to(10.0f).duration(2.0f))
                 .onComplete([&] { ++done; })
                 .start();
    CHECK(engine.size() == 2);
    engine.update(0.5f);
    CHECK_NEAR(x, 5.0f);
    CHECK_NEAR(y, 2.5f);
    engine.update(1.0f);
    CHECK(x == 10.0f);
    CHECK(h.isActive()); // y still running
    CHECK(done == 0);
    engine.update(1.0f);
    CHECK(y == 10.0f);
    CHECK(done == 1);
    CHECK(!h.isActive());
    engine.update(1.0f);
    CHECK(done == 1);
}

TEST(group_handle_controls_every_member) {
    Engine engine;
    float x = 0, y = 0;
    auto h = engine.group().add(engine.tween(x).to(1.0f)).add(engine.tween(y).to(1.0f)).start();
    engine.update(0.25f);
    h.pause();
    CHECK(h.isPaused());
    engine.update(1.0f);
    CHECK_NEAR(x, 0.25f);
    CHECK_NEAR(y, 0.25f);
    h.resume();
    h.setTimeScale(2.0f);
    CHECK(h.timeScale() == 2.0f);
    engine.update(0.125f);
    CHECK_NEAR(x, 0.5f);
    CHECK_NEAR(y, 0.5f);
    h.seek(0.1f);
    CHECK_NEAR(x, 0.1f);
    CHECK_NEAR(y, 0.1f);
}

TEST(group_stagger) {
    Engine engine;
    float items[3] = {0, 0, 0};
    auto g = engine.group().stagger(0.1f);
    for (float& item : items) g.add(engine.tween(item).to(1.0f).duration(1.0f));
    g.start();
    engine.update(0.5f);
    CHECK_NEAR(items[0], 0.5f);
    CHECK_NEAR(items[1], 0.4f);
    CHECK_NEAR(items[2], 0.3f);
}

TEST(group_stop_and_clear_skip_on_complete) {
    Engine engine;
    float x = 0, y = 0;
    int done = 0;
    auto h = engine.group().add(engine.tween(x).to(1.0f)).add(engine.tween(y).to(1.0f))
                 .onComplete([&] { ++done; }).start();
    engine.update(0.5f);
    h.stop();
    CHECK(!h.isActive());
    CHECK(engine.empty());
    engine.group().add(engine.tween(x).to(1.0f)).onComplete([&] { ++done; }).start();
    engine.clear();
    engine.update(2.0f);
    CHECK(done == 0);
}

TEST(group_finish_fires_on_complete) {
    Engine engine;
    float x = 0, y = 0;
    std::string log;
    auto h = engine.group()
                 .add(engine.tween(x).to(1.0f).onComplete([&] { log += "x"; }))
                 .add(engine.tween(y).to(1.0f).delay(5.0f).onComplete([&] { log += "y"; }))
                 .onComplete([&] { log += "G"; })
                 .start();
    h.finish();
    CHECK(x == 1.0f && y == 1.0f);
    CHECK(log == "xyG");
    CHECK(engine.empty());
}

TEST(group_seek_past_end_is_silent) {
    Engine engine;
    float x = 0;
    int done = 0;
    auto h = engine.group().add(engine.tween(x).to(1.0f)).onComplete([&] { ++done; }).start();
    h.seek(10.0f);
    CHECK(x == 1.0f);
    CHECK(done == 0);
    CHECK(!h.isActive());
}

TEST(group_member_overwritten_still_completes) {
    Engine engine;
    float x = 0, y = 0;
    int done = 0;
    engine.group().add(engine.tween(x).to(1.0f)).add(engine.tween(y).to(1.0f).duration(2.0f))
        .onComplete([&] { ++done; }).start();
    engine.update(0.5f);
    engine.tween(y).to(-1.0f).overwrite().start(); // takes y away from the group
    engine.update(1.0f);
    CHECK(done == 1);
}

TEST(empty_group_completes_immediately) {
    Engine engine;
    int done = 0;
    auto h = engine.group().onComplete([&] { ++done; }).start();
    CHECK(done == 1);
    CHECK(!h.isActive());
}

TEST(group_of_chains_and_reused_builders) {
    Engine engine;
    float a = 0, b = 0, c = 0;
    auto fadeIn = engine.tween(a).to(1.0f);
    engine.group().add(fadeIn.then(b).to(1.0f)).add(engine.tween(c).to(1.0f).duration(2.0f)).start();
    engine.update(1.5f);
    CHECK(a == 1.0f);
    CHECK_NEAR(b, 0.5f);
    CHECK_NEAR(c, 0.75f);
    fadeIn.start(); // the builder is still usable on its own
    CHECK(engine.size() == 3);
}

TEST(group_on_complete_can_start_another_group) {
    Engine engine;
    float x = 0, y = 0;
    engine.group().add(engine.tween(x).to(1.0f)).onComplete([&] {
        engine.group().add(engine.tween(y).to(1.0f)).start();
    }).start();
    engine.update(1.0f);
    CHECK(x == 1.0f);
    engine.update(0.5f);
    CHECK_NEAR(y, 0.5f);
}

// --- Lifetime: tweens that stop when their owner is destroyed -----------------

struct Widget {
    float scale = 1.0f;
    float alpha = 0.0f;
    Lifetime lifetime;
};

TEST(destroyed_owner_stops_its_tweens) {
    Engine engine;
    int callbacks = 0;
    auto* w = new Widget;
    auto h = engine.tween(w->scale).to(2.0f).owner(w->lifetime)
                 .onUpdate([&] { ++callbacks; }).onComplete([&] { ++callbacks; }).start();
    engine.update(0.5f);
    CHECK(callbacks == 1);
    delete w; // AddressSanitizer would catch any later write to w->scale
    CHECK(!h.isActive());
    CHECK(engine.empty());
    engine.update(0.5f);
    engine.update(1.0f);
    CHECK(callbacks == 1);
}

TEST(owner_destroyed_inside_its_own_callback) {
    Engine engine;
    auto* w = new Widget;
    int completes = 0;
    engine.tween(w->alpha).to(1.0f).owner(w->lifetime)
        .onUpdate([&] { delete w; w = nullptr; })
        .onComplete([&] { ++completes; })
        .then(completes).to(5) // never reached: the owner is gone
        .start();
    engine.update(2.0f);
    engine.update(2.0f);
    CHECK(w == nullptr);
    CHECK(completes == 0);
    CHECK(engine.empty());
}

TEST(owner_on_one_step_stops_the_whole_chain) {
    Engine engine;
    float other = 0;
    auto* w = new Widget;
    engine.tween(other).to(1.0f).then(w->scale).to(3.0f).owner(w->lifetime).start();
    engine.update(0.5f);
    delete w;
    engine.update(2.0f);
    CHECK_NEAR(other, 0.5f);
    CHECK(engine.empty());
}

TEST(lifetime_reset_stops_bound_tweens) {
    Engine engine;
    Widget w;
    engine.tween(w.scale).to(2.0f).owner(w.lifetime).start();
    engine.tween(w.alpha).to(1.0f).start(); // not bound
    w.lifetime.reset();
    engine.update(0.5f);
    CHECK(w.scale == 1.0f);
    CHECK_NEAR(w.alpha, 0.5f);
    engine.tween(w.scale).to(2.0f).owner(w.lifetime).start(); // the new lifetime works
    engine.update(0.5f);
    CHECK_NEAR(w.scale, 1.5f);
}

TEST(copies_get_their_own_lifetime) {
    Engine engine;
    auto* original = new Widget;
    engine.tween(original->scale).to(2.0f).owner(original->lifetime).start();
    Widget copy = *original;
    engine.tween(copy.scale).to(3.0f).owner(copy.lifetime).start();
    delete original;
    engine.update(0.5f);
    CHECK(engine.size() == 1);
    CHECK_NEAR(copy.scale, 1.0f + 0.5f * (3.0f - 1.0f));
}

TEST(vector_reallocation_stops_tweens_on_old_elements) {
    Engine engine;
    std::vector<Widget> widgets(1);
    engine.tween(widgets[0].scale).to(2.0f).owner(widgets[0].lifetime).start();
    widgets.reserve(widgets.capacity() * 4 + 8); // moves the element, frees the old one
    engine.update(0.5f);                        // must not write to the freed element
    CHECK(engine.empty());
    CHECK(widgets[0].scale == 1.0f);
}

TEST(group_owner) {
    Engine engine;
    auto* w = new Widget;
    int done = 0;
    engine.group()
        .add(engine.tween(w->scale).to(2.0f))
        .add(engine.tween(w->alpha).to(1.0f))
        .owner(w->lifetime)
        .onComplete([&] { ++done; })
        .start();
    engine.update(0.5f);
    delete w;
    engine.update(1.0f);
    CHECK(engine.empty());
    CHECK(done == 0);
}

TEST(stop_tweens_of_in_a_destructor) {
    struct Panel {
        Engine& engine;
        float y = 0;
        explicit Panel(Engine& e) : engine(e) {}
        ~Panel() { engine.stopTweensOf(y); }
    };
    Engine engine;
    auto* p = new Panel(engine);
    engine.tween(p->y).to(100.0f).start();
    engine.update(0.5f);
    delete p;
    engine.update(0.5f);
    CHECK(engine.empty());
}

// --- Curved paths ---------------------------------------------------------------

float dist(const Vec2& a, const Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

TEST(path_line_and_length) {
    Path<Vec2> path;
    path.moveTo({0, 0}).lineTo({10, 0}).lineTo({10, 10});
    CHECK(path.segments() == 2);
    CHECK_NEAR(path.length(), 20.0f);
    CHECK_NEAR(path.point(0.25f).x, 5.0f);
    CHECK_NEAR(path.point(0.75f).y, 5.0f);
    CHECK(path.point(1.0f).x == 10.0f && path.point(1.0f).y == 10.0f);
    CHECK(path.point(-1.0f).x == 0.0f); // clamped
}

TEST(path_cubic_quarter_circle_length) {
    const float k = 0.5522847f; // control distance for a circular arc
    Path<Vec2> path({100, 0});
    path.curveTo({100, 100 * k}, {100 * k, 100}, {0, 100});
    const float quarter = 3.14159265f * 100.0f / 2.0f;
    CHECK(std::fabs(path.length() - quarter) < quarter * 0.001f);
    for (int i = 0; i <= 10; ++i) // stays on the circle
        CHECK(std::fabs(dist(path.point(static_cast<float>(i) / 10.0f), {0, 0}) - 100.0f) < 0.1f);
}

TEST(path_moves_at_even_speed) {
    // Control points bunched near the start: raw bezier u would crawl, then race.
    Path<Vec2> path({0, 0});
    path.curveTo({1, 0}, {2, 0}, {100, 50});
    const int steps = 20;
    const float expected = path.length() / steps;
    Vec2 previous = path.point(0.0f);
    for (int i = 1; i <= steps; ++i) {
        const Vec2 q = path.point(static_cast<float>(i) / steps);
        CHECK(std::fabs(dist(q, previous) - expected) < expected * 0.02f);
        previous = q;
    }
}

TEST(path_quad_and_close) {
    Path<Vec2> path({0, 0});
    path.quadTo({1, 2}, {2, 0});
    CHECK_NEAR(path.point(0.5f).x, 1.0f); // symmetric, so the middle is the apex
    CHECK_NEAR(path.point(0.5f).y, 1.0f);
    path.close();
    CHECK(path.segments() == 2);
    CHECK(path.end().x == 0.0f && path.end().y == 0.0f);
}

TEST(path_through_waypoints) {
    const std::vector<Vec2> waypoints = {{0, 0}, {50, 30}, {100, -20}, {160, 10}};
    const Path<Vec2> path = Path<Vec2>::through(waypoints);
    CHECK(path.segments() == 3);
    const std::vector<Vec2> line = path.polyline(2000);
    CHECK(line.size() == 2000);
    for (const Vec2& w : waypoints) {
        float best = 1e9f;
        for (const Vec2& q : line) best = std::min(best, dist(q, w));
        CHECK(best < 0.1f);
    }
    CHECK(Path<Vec2>::through({}).empty());
    CHECK(Path<Vec2>::through({{3, 4}}).segments() == 0);
}

TEST(path_tangent) {
    Path<Vec2> path({0, 0});
    path.lineTo({0, 10});
    CHECK_NEAR(path.tangent(0.5f).x, 0.0f);
    CHECK_NEAR(path.tangent(0.5f).y, 1.0f);
    Path<Vec2> pinned({0, 0}); // control points on the end points: derivative is 0 there
    pinned.curveTo({0, 0}, {10, 0}, {10, 0});
    CHECK_NEAR(pinned.tangent(0.0f).x, 1.0f);
    CHECK_NEAR(pinned.tangent(1.0f).x, 1.0f);
}

TEST(tween_along_a_path) {
    Engine engine;
    Vec2 pos{-5, -5}; // ignored: along() starts at the path's start
    Path<Vec2> path({0, 0});
    path.lineTo({10, 0}).lineTo({10, 10});
    path.moveTo({0, 0}).lineTo({10, 0}).lineTo({10, 10}); // rebuilding a path works too
    engine.tween(pos).along(path).duration(2.0f).start();
    engine.update(0.0f);
    CHECK(pos.x == 0.0f && pos.y == 0.0f);
    engine.update(1.5f);
    CHECK_NEAR(pos.x, 10.0f);
    CHECK_NEAR(pos.y, 5.0f);
    engine.update(1.0f);
    CHECK(pos.x == 10.0f && pos.y == 10.0f);
}

TEST(path_is_copied_into_the_tween) {
    Engine engine;
    Vec2 pos;
    Path<Vec2> path({0, 0});
    path.lineTo({10, 0});
    engine.tween(pos).along(path).start();
    path.moveTo({0, 0}).lineTo({0, 99});
    engine.update(0.5f);
    CHECK_NEAR(pos.x, 5.0f);
    CHECK_NEAR(pos.y, 0.0f);
}

TEST(orient_faces_the_direction_of_travel) {
    Engine engine;
    Vec2 pos;
    float radians = -1, degrees = -1;
    Path<Vec2> path({0, 0});
    path.lineTo({10, 0}).lineTo({10, 10});
    engine.tween(pos).along(path).orient(radians).start();
    engine.tween(pos).along(path).orientDegrees(degrees).start();
    engine.update(0.25f);
    CHECK_NEAR(radians, 0.0f);
    CHECK_NEAR(degrees, 0.0f);
    engine.update(0.5f);
    CHECK_NEAR(radians, 3.14159265f / 2.0f);
    CHECK_NEAR(degrees, 90.0f);
}

TEST(overshooting_ease_continues_past_the_ends) {
    Engine engine;
    Vec2 pos;
    Path<Vec2> path({0, 0});
    path.lineTo({10, 0});
    engine.tween(pos).along(path).ease(ease::inBack).start();
    engine.update(0.2f);
    CHECK(pos.x < 0.0f); // backs up along the start direction
    CHECK_NEAR(pos.y, 0.0f);
    float peak = 0.0f;
    Vec2 after;
    engine.tween(after).along(path).ease(ease::outBack).onUpdate([&] { peak = std::max(peak, after.x); }).start();
    for (int i = 0; i < 20; ++i) engine.update(0.05f);
    CHECK(peak > 10.0f);
    CHECK(after.x == 10.0f);
}

TEST(paths_in_chains_groups_and_seek) {
    Engine engine;
    Vec2 a, b;
    Path<Vec2> right({0, 0}), up({0, 0});
    right.lineTo({10, 0});
    up.lineTo({0, 10});
    auto h = engine.group()
                 .add(engine.tween(a).along(right).then(a).along(up))
                 .add(engine.tween(b).along(up))
                 .start();
    engine.update(0.75f);
    CHECK_NEAR(a.x, 7.5f);
    CHECK_NEAR(b.y, 7.5f);
    h.seek(0.5f);
    CHECK_NEAR(a.x, 5.0f);
    CHECK_NEAR(b.y, 5.0f);
    engine.update(1.0f); // a is now halfway up its second path
    CHECK(a.x == 0.0f);
    CHECK_NEAR(a.y, 5.0f);
    CHECK(b.y == 10.0f);
}

TEST(along_an_empty_or_single_point_path) {
    Engine engine;
    Vec2 pos{1, 1}, still{1, 1};
    engine.tween(pos).along(Path<Vec2>()).to(Vec2{3, 3}).start(); // empty path: normal tween
    float angle = 7;
    engine.tween(still).along(Path<Vec2>({5, 5})).orient(angle).start();
    engine.update(0.5f);
    CHECK_NEAR(pos.x, 2.0f);
    CHECK(still.x == 5.0f && still.y == 5.0f);
    CHECK(std::isfinite(angle));
}

TEST(one_dimensional_path) {
    Engine engine;
    float x = 0;
    Path<float> path(0.0f);
    path.lineTo(10.0f).lineTo(0.0f);
    engine.tween(x).along(path).start();
    engine.update(0.75f);
    CHECK_NEAR(x, 5.0f);
}

struct Color {
    float r = 0, g = 0, b = 0;
    Color operator+(const Color& o) const { return {r + o.r, g + o.g, b + o.b}; }
    Color operator-(const Color& o) const { return {r - o.r, g - o.g, b - o.b}; }
    Color operator*(float s) const { return {r * s, g * s, b * s}; }
};

TEST(types_without_x_and_y_still_tween) {
    Engine engine;
    Color c;
    engine.tween(c).to(Color{1, 0.5f, 0}).start();
    engine.update(0.5f);
    CHECK_NEAR(c.r, 0.5f);
    CHECK_NEAR(c.g, 0.25f);
}

// --- Multiple owners ---------------------------------------------------------------

struct Ship {
    Vec2 pos;
    float angle = 0.0f;
    Lifetime lifetime;
};

TEST(tween_stops_when_any_owner_goes) {
    for (int which = 0; which < 2; ++which) {
        Engine engine;
        auto* missile = new Ship;
        auto* launcher = new Ship;
        engine.tween(missile->pos).to(Vec2{10, 0}).owner(missile->lifetime).owner(launcher->lifetime).start();
        engine.update(0.5f);
        if (which == 0) {
            delete missile;
            missile = nullptr;
        } else {
            delete launcher;
            launcher = nullptr;
        }
        engine.update(0.5f); // ASan: must not touch a freed Ship
        CHECK(engine.empty());
        delete missile;
        delete launcher;
    }
}

TEST(group_with_several_owners) {
    Engine engine;
    auto* a = new Ship;
    auto* b = new Ship;
    engine.group().add(engine.tween(a->angle).to(1.0f)).owner(a->lifetime).owner(b->lifetime).start();
    delete b;
    engine.update(0.5f);
    CHECK(a->angle == 0.0f);
    CHECK(engine.empty());
    delete a;
}

// --- Tracking a moving target ------------------------------------------------

TEST(track_hits_a_moving_target) {
    Engine engine;
    Vec2 missile{0, 0}, enemy{100, 0};
    engine.tween(missile).track(enemy).duration(1.0f).start();
    // Game logic moves the enemy before the engine updates, as in a real frame.
    enemy = {100, 50};
    engine.update(0.5f);
    CHECK_NEAR(missile.x, 50.0f); // halfway to where the enemy is now
    CHECK_NEAR(missile.y, 25.0f);
    enemy = {100, 100};
    engine.update(0.5f);
    CHECK(missile.x == enemy.x && missile.y == enemy.y);
}

TEST(track_along_a_curve_keeps_the_approach_angle) {
    Engine engine;
    Ship missile;
    Vec2 enemy{100, 0};
    Path<Vec2> path({0, 0});
    path.curveTo({0, -100}, {100, -100}, {100, 0}); // fires up, comes down onto the target
    const Vec2 approach = path.tangent(1.0f);
    engine.tween(missile.pos).along(path).track(enemy).orient(missile.angle).duration(1.0f).start();
    for (int i = 1; i <= 10; ++i) {
        enemy = Vec2{100.0f + 6.0f * static_cast<float>(i), 4.0f * static_cast<float>(i)}; // drifts away
        engine.update(0.1f);
    }
    CHECK(missile.pos.x == enemy.x && missile.pos.y == enemy.y);
    CHECK_NEAR(missile.angle, std::atan2(approach.y, approach.x)); // still diving straight down
}

TEST(path_with_end_moves_the_last_control_point) {
    Path<Vec2> path({0, 0});
    path.lineTo({50, 0}).curveTo({60, -50}, {100, -50}, {100, 0});
    const Path<Vec2> moved = path.withEnd({130, 20});
    CHECK(moved.end().x == 130.0f && moved.end().y == 20.0f);
    CHECK(moved.start().x == 0.0f);
    CHECK_NEAR(moved.tangent(1.0f).x, path.tangent(1.0f).x);
    CHECK_NEAR(moved.tangent(1.0f).y, path.tangent(1.0f).y);
    CHECK(moved.length() > path.length());
    CHECK(path.end().x == 100.0f); // the original is unchanged
    const Path<Vec2> line = Path<Vec2>({1, 1}).withEnd({4, 5});
    CHECK_NEAR(line.length(), 5.0f);
}

TEST(lost_target_flies_on_to_its_last_position) {
    Engine engine;
    Ship missile;
    auto* enemy = new Ship;
    enemy->pos = {100, 0};
    int lost = 0, completes = 0;
    engine.tween(missile.pos).track(enemy->pos, enemy->lifetime).duration(1.0f)
        .onTargetLost([&] { ++lost; })
        .onComplete([&] { ++completes; })
        .start();
    engine.update(0.5f);
    enemy->pos = {80, 20};
    engine.update(0.25f); // last reading: (80, 20)
    delete enemy;         // ASan: the tween must not read enemy->pos from now on
    engine.update(0.1f);
    engine.update(0.1f);
    CHECK(lost == 1);
    engine.update(1.0f);
    CHECK(completes == 1);
    CHECK(missile.pos.x == 80.0f && missile.pos.y == 20.0f);
}

TEST(on_target_lost_can_stop_the_missile) {
    Engine engine;
    Vec2 missile;
    auto* enemy = new Ship;
    enemy->pos = {100, 0};
    int updatesAfter = 0;
    bool exploded = false;
    Vec2 explodedAt{-1, -1};
    Handle h;
    h = engine.tween(missile).track(enemy->pos, enemy->lifetime)
            .onTargetLost([&] { exploded = true; explodedAt = missile; h.stop(); })
            .onUpdate([&] { updatesAfter += exploded ? 1 : 0; })
            .start();
    engine.update(0.5f);
    delete enemy;
    engine.update(0.25f);
    CHECK(exploded);
    CHECK(!h.isActive());
    CHECK(updatesAfter == 0);
    CHECK_NEAR(explodedAt.x, 75.0f); // flew on towards the last known position, then stopped
    engine.update(0.25f);
    CHECK(missile.x == explodedAt.x && missile.y == explodedAt.y); // and stays there
}

TEST(on_target_lost_can_destroy_the_missile_itself) {
    Engine engine;
    auto* missile = new Ship;
    auto* enemy = new Ship;
    enemy->pos = {100, 0};
    int completes = 0;
    engine.tween(missile->pos).track(enemy->pos, enemy->lifetime).owner(missile->lifetime)
        .onTargetLost([&] { delete missile; missile = nullptr; })
        .onUpdate([&] { CHECK(missile != nullptr); })
        .onComplete([&] { ++completes; })
        .start();
    engine.update(0.5f);
    delete enemy;
    engine.update(0.25f); // ASan: nothing may touch the missile after the callback
    engine.update(1.0f);
    CHECK(missile == nullptr);
    CHECK(completes == 0);
    CHECK(engine.empty());
}

TEST(track_without_lifetime_plus_owner_stops_with_the_target) {
    Engine engine;
    Vec2 missile;
    auto* enemy = new Ship;
    engine.tween(missile).track(enemy->pos).owner(enemy->lifetime).start();
    engine.update(0.5f);
    delete enemy;
    engine.update(0.5f);
    CHECK(engine.empty());
}

TEST(each_start_tracks_independently) {
    Engine engine;
    Vec2 m1, m2;
    auto* enemy = new Ship;
    enemy->pos = {10, 0};
    int lost = 0;
    auto missile = engine.tween(m1).track(enemy->pos, enemy->lifetime).onTargetLost([&] { ++lost; });
    missile.start();
    engine.tween(m2).track(enemy->pos, enemy->lifetime).onTargetLost([&] { ++lost; }).start();
    missile.start(); // the same builder again: its own last-known position
    engine.update(0.5f);
    delete enemy;
    engine.update(1.0f);
    CHECK(lost == 3);
    CHECK(m1.x == 10.0f && m2.x == 10.0f);
}

TEST(track_works_for_numbers_ints_and_colours) {
    Engine engine;
    float x = 0, goal = 10;
    int n = 0, goalN = 100;
    Color c, goalC{1, 1, 1};
    engine.tween(x).track(goal).start();
    engine.tween(n).track(goalN).start();
    engine.tween(c).track(goalC).start();
    engine.update(0.5f);
    goal = 20;
    goalN = 50;
    engine.update(0.25f);
    CHECK_NEAR(x, 15.0f);
    CHECK(n == 38);
    CHECK_NEAR(c.r, 0.75f);
}

TEST(seek_and_finish_with_track) {
    Engine engine;
    Vec2 missile, enemy{10, 0};
    auto h = engine.tween(missile).track(enemy).start();
    h.seek(0.5f);
    CHECK_NEAR(missile.x, 5.0f);
    enemy = {20, 0};
    h.finish();
    CHECK(missile.x == 20.0f);
}

TEST(swarm_of_homing_missiles) {
    Engine engine;
    Ship enemy;
    enemy.pos = {300, 0};
    std::vector<Ship> missiles(8);
    int hits = 0;
    auto swarm = engine.group().stagger(0.05f).onComplete([&] { hits = -hits; });
    for (std::size_t i = 0; i < missiles.size(); ++i) {
        Path<Vec2> launch({0, 0});
        const float spread = static_cast<float>(i) * 25.0f - 87.5f;
        launch.curveTo({40, spread * 2}, {200, spread}, enemy.pos);
        swarm.add(engine.tween(missiles[i].pos).along(launch).track(enemy.pos, enemy.lifetime)
                      .orient(missiles[i].angle).owner(missiles[i].lifetime).ease(ease::inQuad)
                      .onComplete([&, i] {
                          CHECK(dist(missiles[i].pos, enemy.pos) < 1e-3f); // on the enemy when it lands
                          ++hits;
                      }));
    }
    swarm.start();
    for (int i = 1; i <= 30; ++i) {
        enemy.pos = Vec2{300.0f - 1.5f * static_cast<float>(i), 4.0f * static_cast<float>(i)}; // evades
        engine.update(1.0f / 20.0f);
    }
    CHECK(hits == -8); // every missile hit, then the group completed
}

// A rotation type with no + - * operators, blended by a custom Interpolate.
struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};
} // namespace

template <> struct ptween::Interpolate<Quat> {
    static Quat lerp(const Quat& a, const Quat& b, float e) {
        // Spherical linear interpolation (shortest arc).
        float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        Quat c = b;
        if (d < 0.0f) {
            d = -d;
            c = Quat{-b.x, -b.y, -b.z, -b.w};
        }
        float ka = 1.0f - e, kb = e;
        if (d < 0.9995f) {
            const float th = std::acos(d);
            ka = std::sin((1.0f - e) * th) / std::sin(th);
            kb = std::sin(e * th) / std::sin(th);
        }
        return Quat{ka * a.x + kb * c.x, ka * a.y + kb * c.y, ka * a.z + kb * c.z, ka * a.w + kb * c.w};
    }
};

namespace {

static_assert(!ptween::detail::canPath<Quat>, "no arithmetic, so no paths");
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

TEST(custom_interpolate_slerps_rotations) {
    ptween::Engine engine;
    Quat q; // identity
    const float h = std::sqrt(0.5f);
    engine.tween(q).to(Quat{0, 0, 1, 0}).duration(1.0f).start(); // 180 degrees about z
    engine.update(0.5f);
    CHECK(near(q.z, h) && near(q.w, h)); // 90 degrees: still unit length, unlike a plain lerp
    engine.update(0.5f);
    CHECK(near(q.z, 1.0f) && near(q.w, 0.0f));
    // Setter tweens use it too.
    Quat got;
    engine.tween<Quat>([&](const Quat& v) { got = v; }).from(Quat{}).to(Quat{0, 0, 1, 0}).start();
    engine.update(0.5f);
    CHECK(near(got.z, h) && near(got.w, h));
}

TEST(owner_shared_ptr_stops_on_destroy) {
    ptween::Engine engine;
    struct Sprite {
        float x = 0.0f;
    };
    auto sprite = std::make_shared<Sprite>();
    bool completed = false;
    const ptween::Handle h =
        engine.tween(sprite->x).to(10.0f).owner(sprite).onComplete([&] { completed = true; }).start();
    engine.update(0.5f);
    CHECK(near(sprite->x, 5.0f));
    CHECK(sprite.use_count() == 1); // only a weak_ptr is held
    sprite.reset();                 // destroyed mid-tween
    engine.update(0.5f);            // must not write to freed memory (ASan checks)
    CHECK(!completed);
    CHECK(!h.isActive());
    CHECK(engine.empty());
}

TEST(owner_weak_ptr_and_null_owners) {
    ptween::Engine engine;
    auto obj = std::make_shared<int>(0);
    std::weak_ptr<int> weak = obj;
    float a = 0.0f, b = 0.0f, c = 0.0f;
    engine.tween(a).to(1.0f).owner(weak).start();
    engine.tween(b).to(1.0f).owner(std::shared_ptr<int>()).start(); // null: stops at once
    engine.tween(c).to(1.0f).owner(std::weak_ptr<int>()).start();   // empty: stops at once
    engine.update(0.5f);
    CHECK(near(a, 0.5f));
    CHECK(b == 0.0f && c == 0.0f);
    obj.reset();
    engine.update(0.5f);
    CHECK(near(a, 0.5f));
    CHECK(engine.empty());
}

TEST(owner_shared_ptr_and_lifetime_mix_on_groups) {
    ptween::Engine engine;
    auto panel = std::make_shared<std::vector<float>>(2, 0.0f);
    ptween::Lifetime screen;
    bool done = false;
    engine.group()
        .add(engine.tween((*panel)[0]).to(1.0f))
        .add(engine.tween((*panel)[1]).to(1.0f))
        .owner(panel)
        .owner(screen)
        .onComplete([&] { done = true; })
        .start();
    engine.update(0.5f);
    screen.reset();
    engine.update(0.5f);
    CHECK(!done && near((*panel)[0], 0.5f));
    CHECK(engine.empty());
}

TEST(track_shared_ptr_target_lost) {
    ptween::Engine engine;
    struct Enemy {
        float x = 10.0f;
    };
    auto enemy = std::make_shared<Enemy>();
    float x = 0.0f;
    int lost = 0;
    engine.tween(x).track(enemy->x, enemy).duration(1.0f).onTargetLost([&] { ++lost; }).start();
    engine.update(0.5f);
    CHECK(near(x, 5.0f));
    enemy.reset(); // freed: must not be read again
    engine.update(0.25f);
    CHECK(lost == 1);
    engine.update(0.25f);
    CHECK(near(x, 10.0f)); // flew on to the last known position
}

TEST(getter_setter_reads_start_when_it_starts) {
    ptween::Engine engine;
    struct Object {
        float x = 0.0f;
        int reads = 0;
        float get() {
            ++reads;
            return x;
        }
        void set(float v) { x = v; }
    } obj;
    auto get = [&] { return obj.get(); };
    auto set = [&](const float& v) { obj.set(v); };
    engine.tween<float>(get, set).to(10.0f).delay(1.0f).duration(1.0f).start();
    obj.x = 4.0f; // moved by something else before the tween begins
    engine.update(0.5f);
    CHECK(obj.reads == 0);
    engine.update(1.0f); // 0.5 s into the tween
    CHECK(obj.reads == 1);
    CHECK_NEAR(obj.x, 7.0f);
    engine.update(1.0f);
    CHECK_NEAR(obj.x, 10.0f);
    CHECK(obj.reads == 1); // read once, not every frame
}

TEST(getter_setter_in_chains) {
    ptween::Engine engine;
    float x = 0.0f;
    std::function<float()> get = [&] { return x; };
    std::function<void(const float&)> set = [&](const float& v) { x = v; };
    engine.tween(get, set).to(5.0f).then(get, set).by(-2.0f).start();
    engine.update(1.0f);
    CHECK_NEAR(x, 5.0f);
    engine.update(0.5f);
    CHECK_NEAR(x, 4.0f); // from 5 (where the first step ended) by -2
    engine.update(0.5f);
    CHECK_NEAR(x, 3.0f);
}

TEST(by_is_relative_to_the_start_value) {
    ptween::Engine engine;
    Vec2 p{1.0f, 1.0f};
    engine.tween(p).by(Vec2{2.0f, -1.0f}).duration(1.0f).repeat(1).yoyo().start();
    engine.update(1.0f);
    CHECK_NEAR(p.x, 3.0f);
    CHECK_NEAR(p.y, 0.0f);
    engine.update(1.0f); // back again
    CHECK_NEAR(p.x, 1.0f);
    int n = 10;
    engine.tween(n).by(5).delay(0.5f).start();
    n = 20; // the start is read when it starts
    engine.update(1.5f);
    CHECK(n == 25);
    float f = 0.0f;
    engine.tween(f).to(9.0f).by(1.0f).start(); // the last of to()/by() wins
    engine.update(1.0f);
    CHECK_NEAR(f, 1.0f);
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
