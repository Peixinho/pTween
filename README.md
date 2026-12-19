# pTween

A small, header-only tweening library for C++17, made for UI animation and 2D games.

```cpp
#include <ptween/ptween.hpp>

ptween::Engine engine;
float x = 0.0f;

engine.tween(x).to(10.0f).duration(2.0f).ease(ptween::ease::outElastic).start();

// once per frame:
engine.update(deltaSeconds);
```

- **Header-only, no dependencies.** Copy `include/` into your project or use CMake.
- **Safe by design.** The engine owns every tween. `start()` returns a `Handle` that you can keep and use safely after the tween ends, after it is stopped, and even after the engine is destroyed. Tweens can be started, stopped or cleared from inside their own callbacks.
- **Tweens any value type** with `a + (b - a) * t`: `float`, `double`, `int` (rounded), or your own vector and colour types.
- **31 easing functions** (Penner's equations), CSS-style `cubicBezier`, or any `float(float)` function or lambda.
- **Built for UI:** `overwrite()` stops older tweens of the same value, so fast hover in/out never fights. Groups run tweens in parallel, with stagger for lists.
- **Safe with widgets that die mid-animation:** bind tweens to a `Lifetime` member and they stop when the widget is destroyed.
- **Built for games:** time scale per engine and per tween for slow motion and pausing, plus `finish()` and `seek()` to skip or scrub.
- **Chains, delays, repeats and yoyo**, with leftover frame time carried over, so a long frame lands exactly where it should.

## Using it

### With CMake

```cmake
add_subdirectory(pTween)            # or FetchContent / find_package(ptween)
target_link_libraries(my_game PRIVATE ptween::ptween)
```

After `cmake --install`, `find_package(ptween 2 REQUIRED)` works too.

### Without CMake

Add `include/` to your include path. Both headers together are about 1,000 lines.

## Guide

### Tweens

```cpp
engine.tween(x)
    .from(0.0f)          // optional: defaults to x's value when the tween begins
    .to(100.0f)          // optional: defaults to the start value
    .duration(1.5f)      // default 1
    .delay(0.25f)        // default 0
    .ease(ptween::ease::inOutCubic)
    .start();
```

Nothing runs until `start()`. A tween begins on the next `engine.update()`. `update()` takes the time since the last frame, in whatever unit you use for durations.

### Repeat and yoyo

```cpp
engine.tween(scale).to(1.2f).duration(0.3f).repeat(1).yoyo().start();            // pulse once
engine.tween(angle).from(0.0f).to(360.0f).repeat(ptween::infinite).start();       // spin forever
```

`repeat(n)` plays `n` extra times. `yoyo()` plays every other repeat backwards.

### Chains

`then()` adds a tween that starts when the previous one completes. It reads its start value at that moment, so it carries on from wherever the target is.

```cpp
engine.tween(alpha).to(1.0f).duration(0.5f)
      .then(position).to(Vec2{100, 40}).ease(ptween::ease::outBounce)
      .then(alpha).to(0.0f).delay(2.0f)
      .start();
```

Each step in a chain can have its own easing, delay, repeat and callbacks.

### Groups

A group runs several tweens or chains at the same time, under one handle:

```cpp
ptween::Handle h = engine.group()
    .add(engine.tween(panel.y).to(0.0f).ease(ptween::ease::outBack))
    .add(engine.tween(panel.alpha).to(1.0f).duration(0.3f))
    .add(engine.tween(title.scale).from(0.8f).to(1.0f).delay(0.1f))
    .onComplete([] { /* every member has finished */ })
    .start();
```

The handle's `pause()`, `resume()`, `stop()`, `finish()`, `seek()` and `setTimeScale()` act on every member, and `isActive()` stays true until the last one ends.

`stagger()` starts each member a little after the one before, which suits menus and lists:

```cpp
auto list = engine.group().stagger(0.05f);
for (Item& item : items)
    list.add(engine.tween(item.x).from(-40.0f).to(0.0f).duration(0.25f));
list.start();
```

The group's `onComplete` fires once every member has ended. Stopping, clearing or seeking past the end skips it, and so does the owner being destroyed (see below). A member taken over by `overwrite()` or stopped with `stopTweensOf()` counts as ended.

### Callbacks

```cpp
engine.tween(x).to(1.0f)
    .onStart([] { /* when the tween begins, after any delay */ })
    .onUpdate([] { /* after every value change */ })
    .onComplete([] { /* when the tween ends */ })
    .start();
```

### Setters

Tween something that isn't a plain variable:

```cpp
engine.tween<float>([&](const float& v) { sprite.setOpacity(v); })
      .from(0.0f).to(1.0f).start();
```

### Controlling tweens

```cpp
ptween::Handle h = engine.tween(x).to(1.0f).start();

h.pause();
h.resume();
h.stop();              // stops where it is; no more callbacks
h.finish();            // jumps to the end now and fires the remaining callbacks
h.seek(0.75f);         // moves to 0.75s from the start, without callbacks
h.setTimeScale(0.5f);  // this tween at half speed
h.isActive();          // false once finished or stopped
h.isPaused();

engine.pauseAll();
engine.resumeAll();
engine.clear();              // stop everything
engine.stopTweensOf(x);      // stop every tween (chain) that touches x
engine.isTweening(x);
engine.setTimeScale(0.2f);   // slow motion for the whole engine
engine.size();               // tweens (chains) still running
```

A handle controls the whole chain it was started from. `finish()` on a tween that repeats forever ends it after its current play. `seek()` counts delays, and seeking past the end finishes the tween silently.

### UI: hover, press and other states

When a value can be retargeted at any moment, use `overwrite()`. Starting the new tween stops every older tween of the same variable, so the two never fight:

```cpp
void onHover(bool hovered) {
    engine.tween(button.scale).to(hovered ? 1.1f : 1.0f).duration(0.15f)
          .ease(ptween::ease::outQuad).overwrite().start();
}
```

The new tween starts from wherever the old one left off. `overwrite()` works on variables; setter tweens have no variable to compare, so use a handle's `stop()` for those.

### Games: slow motion, pausing and skipping

Use one engine for gameplay and one for the UI, so the menu keeps animating while the game is paused:

```cpp
ptween::Engine game, ui;

game.setTimeScale(paused ? 0.0f : 1.0f);  // or 0.2f for bullet time
game.update(dt);
ui.update(dt);
```

To let the player skip a cutscene or an intro animation, call `handle.finish()`. Every value lands on its final state and the remaining `onComplete` callbacks still run.

### Value types

A type works if it supports `T + (T - T) * float`, for example:

```cpp
struct Vec2 {
    float x, y;
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};
```

`glm::vec2`/`vec3`/`vec4` work as they are.

### Easing

`linear`, then `in`, `out` and `inOut` versions of `Quad`, `Cubic`, `Quart`, `Quint`, `Sine`, `Expo`, `Circ`, `Back`, `Elastic` and `Bounce`, for example `ptween::ease::outBack`. Every one returns exactly 0 at the start and exactly 1 at the end.

`cubicBezier(x1, y1, x2, y2)` takes the same four numbers as CSS `cubic-bezier()`, so you can paste curves from Figma, CSS or cubic-bezier.com:

```cpp
.ease(ptween::ease::cubicBezier(0.25f, 0.1f, 0.25f, 1.0f))    // CSS "ease"
.ease(ptween::ease::cubicBezier(0.34f, 1.56f, 0.64f, 1.0f))   // springy overshoot
```

Custom easing:

```cpp
.ease([](float t) { return t * t * (3.0f - 2.0f * t); })   // smoothstep
```

### Widgets that are destroyed mid-animation

A tween writes to the variable you gave it. If the object holding that variable is destroyed first, as happens all the time with UI widgets, the tween would write to freed memory. To prevent that, give the object a `ptween::Lifetime` and bind its tweens with `owner()`:

```cpp
struct Button {
    float scale = 1.0f;
    ptween::Lifetime lifetime;   // stops every tween bound to it when the Button dies

    void onHover(ptween::Engine& engine, bool hovered) {
        engine.tween(scale).to(hovered ? 1.1f : 1.0f).duration(0.15f)
              .overwrite().owner(lifetime).start();
    }
};
```

Once the button is destroyed, its tweens stop. They never touch the button's memory again and never fire its callbacks, even when the button is destroyed from inside one of those callbacks. Groups take `owner()` too, which binds every member.

Details:
- Copying or moving an object gives the copy a fresh `Lifetime`. That is what you want: the tweens were started on the original's members, so they stop with the original. When a `std::vector<Button>` grows and moves its elements, tweens on the old elements stop instead of writing to freed memory.
- `lifetime.reset()` stops every tween bound so far, without destroying the object.
- Without `Lifetime`, call `engine.stopTweensOf(member)` in the destructor.

### Rules

- A tweened variable must outlive its tween: bind it with `owner()` or stop it first.
- One engine per thread. The engine is not thread-safe.
- Calling `engine.update()` from inside a callback is ignored.

## Building the tests and example

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/ptween_example
```

## Upgrading from pTween 0.1

Version 2 is a rewrite with a new API.

| 0.1 | 2.0 |
| --- | --- |
| `pTween(&x)->To(10)->Duration(5)->Play()` | `engine.tween(x).to(10.0f).duration(5.0f).start()` |
| `->Transition(pTweenTransitions::EaseInOutElastic)` | `.ease(ptween::ease::inOutElastic)` |
| `->Yoyo()` | `.repeat(1).yoyo()` |
| `->Chain(&y)` | `.then(y)` |
| `->OnEndCallBack(obj, &Class::fn)` | `.onComplete([&] { obj->fn(); })` |
| `pTweenStep(absoluteTime)` | `engine.update(deltaTime)` |
| `pTween::Destroy(tween)` | `handle.stop()` |
| `pTweenDeleteAllTweens()` | `engine.clear()` |
| (none) | `engine.group()` for parallel tweens |
| `pTweenPauseAllTweens()` / `pTweenResumeAllTweens()` | `engine.pauseAll()` / `engine.resumeAll()` |

The library no longer depends on FastDelegate or Signal, so it is now MIT-licensed throughout. The easing equations are Robert Penner's, under the BSD licence included in `LICENSE`.

## License

MIT. See [LICENSE](LICENSE).
