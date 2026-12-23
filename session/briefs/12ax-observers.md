# 12ax: observers, the frame, and animations in time

Needs 12at's items 1 (the interface table) and 2 (events and their constructors) on `main`. `tests/chromium.idl` has every interface, member, length and flag. You own
`IntersectionObserver` and `ResizeObserver` with their entries, `IdleDeadline`, `MediaQueryList`, `Animation`, `AnimationEffect`, `KeyframeEffect`, `AnimationTimeline`,
`DocumentTimeline`, `CSSAnimation`, `CSSTransition`, `Element.animate()` and `getAnimations()`, `PerformanceObserver` (its entries are 12at-3's), `ReportingObserver`.
Scroll and view timelines and triggers are 12bj's.

**Today**: `IntersectionObserver is not defined`, `$(...).animate is not a function`; a `requestAnimationFrame` callback is a timer of its own (`src/script/script.c`, `H_RAF`,
run by `js_run_timers`), with no rendering step after it; a script reads every animation at its END (`CSS_REST_MS` 10,000 in `src/css/css.c`, `css_animate`), whatever the
clock says; no animation or transition event is fired, so code that waits for `transitionend` or `finished` waits for ever.

**Measured**, Chromium 159: `12ax-observers.html` and `12ax-animate.html` beside this file, their consoles in the `.chromium` files (`node cr-console.js URL WAIT`). Five runs of
each: the second is the same line for line; in the first only the `IO` lines move against LATER frames' `rAF` and `idle` (a frame's intersections are a task after it), so
a gate page keeps them apart by a timer.

In order of value:

1. **The frame** (HTML, "update the rendering"): one step of the event loop a 60th of a second of virtual time, run while a callback, an observation, a running animation or a
   change of the DOM asks for one and not otherwise (a page at rest must end as soon as it does today): scroll events, media queries' changes, animations' events, the
   `requestAnimationFrame` callbacks of the frame all with one time, style and layout, resize observations, then intersection observations; microtasks after each callback. Frames of
   every document in one step (`src/script/frames.c`, `script_frames_run`).
2. **`ResizeObserver`**: the first notification for a size other than 0 by 0, `content-box`, `border-box` and `device-pixel-content-box` (the profile's device pixel ratio), `contentRect`'s place
   by the padding, inline boxes 0, SVG elements their bounding box, vertical writing modes' inline and block sizes, depth order and the loop's error event ("ResizeObserver loop completed with
   undelivered notifications.", no `error` object), an element removed or not drawn.
3. **`IntersectionObserver`**: thresholds and what crossing one is (edge-adjacent and empty targets too), `rootMargin` and `scrollMargin` (grammar, percentages, the errors' words), an element or a document as root,
   clipping by each scroller, `overflow: clip`, `clip-path` and frame on the way, transforms, `rootBounds` null across origins, `trackVisibility` with `delay`, `takeRecords`, one task a document.
   What `loading=lazy` images do is measured beside it.
4. **The clock in the cascade**: an animation's or a transition's value is that of the document's timeline when a script asks or a frame is made, and of the rest time only for the final drawing, as today (every
   gate of tests/pages with animations stays as it is). One table of the document's animations (its contract in the module's `.pl`) that CSS animations, transitions and scripts' own share, which the
   cascade reads in Web Animations' composite order; `ambitious why` still names what won.
5. **Transitions**: started when a style change event finds a new after-change value (computed values as Chromium has them, `transition-behavior`, reversing's shortened times, `@starting-style`),
   cancelled by `display: none`; their events and the animations' (`run`, `start`, `end`, `cancel`, `iteration`), sorted as Chromium sorts them, `elapsedTime` in seconds.
6. **Web Animations**: `animate()` with both keyframe forms and every option, `play`, `pause`, `reverse`, `finish`, `cancel`, `updatePlaybackRate`, `persist`, `commitStyles`, `currentTime` and `startTime` set, `ready` and `finished`,
   `onfinish`, `getTiming`, `getComputedTiming`, `getKeyframes`, `setKeyframes`, `composite` add and accumulate, a filling animation replaced; every error in the probe in Chromium's words.
7. `requestIdleCallback` between frames with its `timeout`, a `MediaQueryList`'s `change` where something can change it (`resizeTo` of a frame, a frame's size), `PerformanceObserver` with `buffered`.

**Watch for**: the horizon of 10 s of virtual time must still end an infinite animation or a `requestAnimationFrame` loop, at no more than one style and layout a frame, and only where something
reads or observes: a page with an endless loop and nothing observed costs what it costs now (time it before and after). The collector: an observer lives while it observes something reachable or
its callback can still be called; a running animation with a listener lives.

Gates: a page an item with Chromium's console, again with a collection at every chance (`AMB_GC_STRESS`); drawings at rest beside Chromium's; from npm in the scratchpad only: `framer-motion` and `gsap`, `aos`,
`react-intersection-observer`, `@tanstack/virtual-core`, `swiper`, `lazysizes`, each on a small page whose text and boxes equal Chromium's.
