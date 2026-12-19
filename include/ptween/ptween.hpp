// pTween - a small, header-only tweening library for C++17.
// SPDX-License-Identifier: MIT
//
//     ptween::Engine engine;
//     float x = 0.0f;
//     engine.tween(x).to(10.0f).duration(2.0f).ease(ptween::ease::outCubic).start();
//     // every frame:
//     engine.update(deltaSeconds);
//
// The engine owns every tween. start() returns a Handle that stays safe to
// use after the tween has finished, been stopped, or the engine is gone.
// Not thread-safe: use one engine per thread.

#ifndef PTWEEN_PTWEEN_HPP
#define PTWEEN_PTWEEN_HPP

#include "ease.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#define PTWEEN_VERSION_MAJOR 2
#define PTWEEN_VERSION_MINOR 0
#define PTWEEN_VERSION_PATCH 0

namespace ptween {

// An easing function: normalized time in [0, 1] -> progress (0 at 0, 1 at 1).
using Ease = std::function<float(float)>;
using Callback = std::function<void()>;

// Pass to repeat() to repeat forever.
inline constexpr int infinite = -1;

class Engine;
class Handle;
template <class T> class TweenBuilder;

namespace detail {

struct Step {
    float duration = 1.0f;
    float delay = 0.0f;
    int repeat = 0;
    bool yoyo = false;
    Ease ease = ease::linear;
    const void* target = nullptr;     // tweened variable, or null for setters
    bool overwrite = false;
    std::function<void()> begin;      // captures the start value (once)
    std::function<void(float)> apply; // writes the value for an eased progress
    Callback onStart;
    Callback onUpdate;
    Callback onComplete;
};

struct Chain {
    std::vector<Step> steps;
    std::size_t current = 0;
    float delayLeft = 0.0f;
    float elapsed = 0.0f;
    std::int64_t iteration = 0;
    float timeScale = 1.0f;
    bool entered = false;
    bool paused = false;
    bool alive = true;
    bool finishing = false; // finish(): run to the end now
    bool silent = false;    // seek(): no callbacks
};

inline float sanitizeTime(float t) { return (t > 0.0f && std::isfinite(t)) ? t : 0.0f; }

template <class T> T lerp(const T& a, const T& b, float e) {
    if constexpr (std::is_integral_v<T>) {
        return static_cast<T>(std::llround(static_cast<double>(a) +
                                           (static_cast<double>(b) - static_cast<double>(a)) * e));
    } else {
        return static_cast<T>(a + (b - a) * e);
    }
}

class Registry {
public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    std::uint64_t add(std::vector<Step> steps) {
        assert(!steps.empty());
        for (const Step& s : steps)
            if (s.overwrite && s.target) stopTarget(s.target);
        Chain chain;
        chain.delayLeft = steps.front().delay;
        chain.steps = std::move(steps);
        const std::uint64_t id = nextId_++;
        chains_.emplace(id, std::move(chain));
        return id;
    }

    Chain* find(std::uint64_t id) {
        auto it = chains_.find(id);
        return (it != chains_.end() && it->second.alive) ? &it->second : nullptr;
    }

    void stop(std::uint64_t id) {
        auto it = chains_.find(id);
        if (it == chains_.end()) return;
        it->second.alive = false;
        if (!updating_) chains_.erase(it);
    }

    // Stops every tween whose chain touches the given variable.
    void stopTarget(const void* target) {
        for (auto it = chains_.begin(); it != chains_.end();) {
            bool touches = false;
            for (const Step& s : it->second.steps) touches = touches || s.target == target;
            if (touches) {
                it->second.alive = false;
                if (!updating_) {
                    it = chains_.erase(it);
                    continue;
                }
            }
            ++it;
        }
    }

    bool hasTarget(const void* target) const {
        for (const auto& kv : chains_) {
            if (!kv.second.alive) continue;
            for (const Step& s : kv.second.steps)
                if (s.target == target) return true;
        }
        return false;
    }

    void update(float dt) {
        if (updating_) return; // update() called from a callback: ignored
        dt = sanitizeTime(dt) * timeScale_;
        // Callbacks may add, stop or clear tweens while we iterate. std::map
        // nodes stay put on insertion, and removals are deferred to purge().
        Guard guard(*this);
        std::vector<std::uint64_t> ids;
        ids.reserve(chains_.size());
        for (const auto& kv : chains_) ids.push_back(kv.first);
        for (std::uint64_t id : ids) {
            Chain* chain = find(id);
            if (chain && !chain->paused) advance(*chain, sanitizeTime(dt * chain->timeScale));
        }
    }

    // Runs a chain to its end right now, firing the remaining callbacks.
    // Infinite repeats end after the current play.
    void finish(std::uint64_t id) {
        Chain* c = find(id);
        if (!c || c->finishing) return;
        Guard guard(*this);
        c->finishing = true;
        advance(*c, std::numeric_limits<float>::infinity());
    }

    // Moves a chain to `time` (in its own seconds, delays included) without
    // firing callbacks. Seeking past the end finishes the chain.
    void seek(std::uint64_t id, float time) {
        Chain* c = find(id);
        if (!c || c->finishing || c->silent || !std::isfinite(time)) return;
        Guard guard(*this);
        c->current = 0;
        c->entered = false;
        c->elapsed = 0.0f;
        c->iteration = 0;
        c->delayLeft = c->steps.front().delay;
        c->silent = true;
        advance(*c, sanitizeTime(time));
        c->silent = false;
    }

    void setTimeScale(float scale) { timeScale_ = sanitizeTime(scale); }
    float timeScale() const { return timeScale_; }

    void setPausedAll(bool paused) {
        for (auto& kv : chains_) kv.second.paused = paused;
    }

    void clear() {
        if (updating_) {
            for (auto& kv : chains_) kv.second.alive = false;
        } else {
            chains_.clear();
        }
    }

    std::size_t size() const {
        std::size_t n = 0;
        for (const auto& kv : chains_) n += kv.second.alive ? 1 : 0;
        return n;
    }

private:
    // Defers removals while chains are being advanced. Nests safely.
    struct Guard {
        explicit Guard(Registry& r) : r_(r), outer_(!r.updating_) { r_.updating_ = true; }
        ~Guard() {
            if (!outer_) return;
            r_.updating_ = false;
            r_.purge();
        }
        Registry& r_;
        bool outer_;
    };

    void purge() {
        for (auto it = chains_.begin(); it != chains_.end();) {
            it = it->second.alive ? std::next(it) : chains_.erase(it);
        }
    }

    static void applyAt(const Step& s, const Chain& c, float t) {
        if (s.yoyo && (c.iteration % 2) != 0) t = 1.0f - t;
        const float e = t <= 0.0f ? 0.0f : (t >= 1.0f ? 1.0f : s.ease(t));
        s.apply(e);
    }

    static bool interrupted(const Chain& c) {
        return !c.alive || (c.paused && !c.finishing && !c.silent);
    }

    static void fire(const Chain& c, const Callback& fn) {
        if (fn && !c.silent) fn();
    }

    // Advances one chain by dt, carrying leftover time across iterations and
    // steps so a long frame lands exactly where it should.
    static void advance(Chain& c, float remaining) {
        for (;;) {
            const Step& s = c.steps[c.current];

            if (!c.entered) {
                if (c.delayLeft > 0.0f) {
                    if (remaining < c.delayLeft) {
                        c.delayLeft -= remaining;
                        return;
                    }
                    remaining -= c.delayLeft;
                    c.delayLeft = 0.0f;
                }
                c.entered = true;
                c.elapsed = 0.0f;
                c.iteration = 0;
                s.begin();
                applyAt(s, c, 0.0f);
                fire(c, s.onStart);
                if (interrupted(c)) return;
            }

            const float left = s.duration - c.elapsed;
            if (remaining < left) {
                c.elapsed += remaining;
                applyAt(s, c, c.elapsed / s.duration);
                fire(c, s.onUpdate);
                return;
            }

            remaining -= left;
            c.elapsed = s.duration;
            if (c.finishing && s.repeat != infinite) c.iteration = s.repeat; // land on the final play
            applyAt(s, c, 1.0f);
            fire(c, s.onUpdate);
            if (interrupted(c)) return;

            const bool forever = s.repeat == infinite && s.duration > 0.0f;
            if (!c.finishing && (forever || c.iteration < s.repeat)) {
                ++c.iteration;
                c.elapsed = 0.0f;
                // Skip whole plays in one go, so a huge dt (an app that was
                // suspended, say) cannot spin here for millions of loops.
                if (s.duration > 0.0f && remaining >= s.duration) {
                    const double d = s.duration;
                    const double plays = std::floor(static_cast<double>(remaining) / d);
                    if (forever) {
                        // Only the parity matters for yoyo.
                        c.iteration += std::fmod(plays, 2.0) != 0.0 ? 1 : 0;
                        remaining = static_cast<float>(std::fmod(static_cast<double>(remaining), d));
                    } else {
                        const double skip = std::min(plays, static_cast<double>(s.repeat - c.iteration));
                        c.iteration += static_cast<std::int64_t>(skip);
                        remaining = static_cast<float>(
                            std::max(0.0, static_cast<double>(remaining) - skip * d));
                    }
                }
                continue;
            }

            fire(c, s.onComplete);
            if (!c.alive) return;
            if (c.current + 1 >= c.steps.size()) {
                c.alive = false;
                return;
            }
            ++c.current;
            c.entered = false;
            c.delayLeft = c.steps[c.current].delay;
            if (interrupted(c)) return;
        }
    }

    std::map<std::uint64_t, Chain> chains_;
    std::uint64_t nextId_ = 1;
    float timeScale_ = 1.0f;
    bool updating_ = false;
};

} // namespace detail

// Refers to a started tween (or chain of tweens). Cheap to copy. Every method
// is a safe no-op once the tween has ended or its engine has been destroyed.
class Handle {
public:
    Handle() = default;

    void pause() {
        if (detail::Chain* c = chain()) c->paused = true;
    }
    void resume() {
        if (detail::Chain* c = chain()) c->paused = false;
    }
    // Stops where it is. No further callbacks fire.
    void stop() {
        if (auto r = registry_.lock()) r->stop(id_);
    }
    // Jumps to the end now, firing the remaining callbacks. A tween that
    // repeats forever ends after its current play.
    void finish() {
        if (auto r = registry_.lock()) r->finish(id_);
    }
    // Moves to `seconds` from the start (delays included) without firing
    // callbacks. Seeking past the end finishes the tween silently.
    void seek(float seconds) {
        if (auto r = registry_.lock()) r->seek(id_, seconds);
    }
    // Speed of this tween: 1 is normal, 0.5 half speed, 2 double speed.
    void setTimeScale(float scale) {
        if (detail::Chain* c = chain()) c->timeScale = detail::sanitizeTime(scale);
    }
    float timeScale() const {
        const detail::Chain* c = chain();
        return c ? c->timeScale : 1.0f;
    }
    bool isActive() const { return chain() != nullptr; }
    bool isPaused() const {
        const detail::Chain* c = chain();
        return c && c->paused;
    }
    explicit operator bool() const { return isActive(); }

private:
    template <class> friend class TweenBuilder;

    Handle(std::weak_ptr<detail::Registry> registry, std::uint64_t id)
        : registry_(std::move(registry)), id_(id) {}

    detail::Chain* chain() const {
        auto r = registry_.lock();
        return r ? r->find(id_) : nullptr;
    }

    std::weak_ptr<detail::Registry> registry_;
    std::uint64_t id_ = 0;
};

// Describes one tween, plus any tweens before it in a chain. Nothing runs
// until start(); a builder can be started more than once.
template <class T> class TweenBuilder {
public:
    using Setter = std::function<void(const T&)>;

    // Start value. Defaults to the target's value when the tween begins.
    TweenBuilder& from(const T& value) {
        from_ = value;
        return *this;
    }
    // End value. Defaults to the start value (the tween then only waits).
    TweenBuilder& to(const T& value) {
        to_ = value;
        return *this;
    }
    // In seconds (or whatever unit you pass to update()). Default 1.
    TweenBuilder& duration(float seconds) {
        step_.duration = seconds > 0.0f ? seconds : 0.0f;
        return *this;
    }
    // Wait before this tween begins.
    TweenBuilder& delay(float seconds) {
        step_.delay = seconds > 0.0f ? seconds : 0.0f;
        return *this;
    }
    TweenBuilder& ease(Ease fn) {
        step_.ease = fn ? std::move(fn) : Ease(ease::linear);
        return *this;
    }
    // Extra plays after the first. Pass ptween::infinite to loop forever.
    TweenBuilder& repeat(int times) {
        step_.repeat = times < 0 ? infinite : times;
        return *this;
    }
    // Play every other repeat backwards. Use with repeat(1) or more.
    TweenBuilder& yoyo(bool enabled = true) {
        step_.yoyo = enabled;
        return *this;
    }
    // Stop every other tween of this variable when this one starts. Ideal for
    // UI states such as hover in/out. No effect on setter tweens.
    TweenBuilder& overwrite(bool enabled = true) {
        step_.overwrite = enabled;
        return *this;
    }
    TweenBuilder& onStart(Callback fn) {
        step_.onStart = std::move(fn);
        return *this;
    }
    TweenBuilder& onUpdate(Callback fn) {
        step_.onUpdate = std::move(fn);
        return *this;
    }
    TweenBuilder& onComplete(Callback fn) {
        step_.onComplete = std::move(fn);
        return *this;
    }

    // Adds another tween that starts when this one completes. Its start value
    // is read when it begins, so it continues from wherever the target is.
    template <class U> TweenBuilder<U> then(U& target) const {
        return TweenBuilder<U>(registry_, withThis(), &target, {});
    }
    template <class U> TweenBuilder<U> then(std::function<void(const U&)> setter) const {
        return TweenBuilder<U>(registry_, withThis(), nullptr, std::move(setter));
    }

    // Schedules the whole chain. It begins on the next Engine::update().
    Handle start() const {
        auto registry = registry_.lock();
        if (!registry) return Handle();
        return Handle(registry_, registry->add(withThis()));
    }

private:
    friend class Engine;
    template <class> friend class TweenBuilder;

    TweenBuilder(std::weak_ptr<detail::Registry> registry, std::vector<detail::Step> before,
                 T* target, Setter setter)
        : registry_(std::move(registry)), before_(std::move(before)), target_(target),
          setter_(std::move(setter)) {}

    struct Values {
        T* target;
        Setter setter;
        std::optional<T> from;
        std::optional<T> to;
        std::optional<T> a;
        std::optional<T> b;
    };

    std::vector<detail::Step> withThis() const {
        std::vector<detail::Step> steps = before_;
        detail::Step s = step_;
        s.target = target_;
        auto v = std::make_shared<Values>(Values{target_, setter_, from_, to_, {}, {}});
        s.begin = [v] {
            if (v->a) return; // already captured (seek() replays steps)
            if (v->from) {
                v->a = v->from;
            } else if (v->target) {
                v->a = *v->target;
            } else if constexpr (std::is_default_constructible_v<T>) {
                v->a = T{}; // setter tween without from(): start from T{}
            } else {
                assert(!"ptween: a setter tween of this type needs from()");
            }
            v->b = v->to ? v->to : v->a;
        };
        s.apply = [v](float e) {
            if (!v->a) return;
            const T value = detail::lerp(*v->a, *v->b, e);
            if (v->target) *v->target = value;
            if (v->setter) v->setter(value);
        };
        steps.push_back(std::move(s));
        return steps;
    }

    std::weak_ptr<detail::Registry> registry_;
    std::vector<detail::Step> before_;
    T* target_ = nullptr;
    Setter setter_;
    std::optional<T> from_;
    std::optional<T> to_;
    detail::Step step_;
};

// Owns and drives tweens. Call update() once per frame.
class Engine {
public:
    Engine() : registry_(std::make_shared<detail::Registry>()) {}
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Tween a variable. It must outlive the tween (or stop the tween first).
    // T needs T + (T - T) * float, e.g. float, double, int or a vector type.
    template <class T> TweenBuilder<T> tween(T& target) {
        return TweenBuilder<T>(registry_, {}, &target, {});
    }

    // Tween a value you apply yourself, e.g. to a setter or a property.
    template <class T> TweenBuilder<T> tween(std::function<void(const T&)> setter) {
        return TweenBuilder<T>(registry_, {}, nullptr, std::move(setter));
    }

    // Advance every running tween by dt (seconds since the last update).
    void update(float dt) { registry_->update(dt); }

    // Stop every tween of a variable, and whether any is running.
    template <class T> void stopTweensOf(const T& target) { registry_->stopTarget(&target); }
    template <class T> bool isTweening(const T& target) const { return registry_->hasTarget(&target); }

    // Speed of every tween in this engine: 1 normal, 0.2 slow motion, 0 frozen.
    void setTimeScale(float scale) { registry_->setTimeScale(scale); }
    float timeScale() const { return registry_->timeScale(); }

    void pauseAll() { registry_->setPausedAll(true); }
    void resumeAll() { registry_->setPausedAll(false); }
    // Stops every tween. No further callbacks fire.
    void clear() { registry_->clear(); }
    // Number of tweens (chains) not yet finished or stopped.
    std::size_t size() const { return registry_->size(); }
    bool empty() const { return size() == 0; }

private:
    std::shared_ptr<detail::Registry> registry_;
};

} // namespace ptween

#endif // PTWEEN_PTWEEN_HPP
