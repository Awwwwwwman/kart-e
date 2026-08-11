# Edge-Following State Machine — Simulation Lab

A self-contained simulator for a two-sensor, two-motor robot that follows the
**outline of black regions** painted on a white field.

Open `edge-follower-sim.html` in any modern browser. No build step, no server,
no dependencies.

```
simulation/
└── edge-follower-sim.html   # arena + robot + state machine + UI, one file
```

---

## The robot

| | |
|---|---|
| Drive | Differential — two independently commanded wheels, 26 px apart |
| Sensors | Two downward-facing reflectance sensors at the front corners |
| Sensor output | One bit each: `BLACK` or `white` |
| Motor input | One command each, `-1.0 … +1.0` |
| Control rate | 100 Hz, fixed, independent of the frame rate |

The controller sees **two bits** and writes **two numbers**. It has no map, no
odometry, and no knowledge of the shapes — exactly like the real thing.

### Sensor model

Each sensor averages the darkness of a small disc of floor (`0.0` = white,
`1.0` = black) and thresholds it with a **Schmitt trigger**: it flips to black
above `0.60` and back to white below `0.40`. Without that hysteresis band, a
sensor parked on the boundary rattles between the two readings every tick and
the state machine thrashes.

---

## The idea: ride the boundary, don't chase a line

The robot does **not** try to centre itself on anything. It keeps the black
region under *one* sensor and white under the other. That straddle is a stable
equilibrium, and holding it drags the robot all the way around the perimeter
of the shape.

Pick which side the black should sit on with the **Black on** dropdown:

- `robot's left` → the **left** sensor is the *inner* sensor, and the robot
  travels counter-clockwise around an island.
- `robot's right` → mirror image, clockwise.

The state machine is written in terms of *inner* and *outer*, so both
directions come from the same code.

---

## States

Four of the states come straight from the four sensor combinations:

| inner | outer | Meaning | State | Motors |
|---|---|---|---|---|
| BLACK | white | Perfect straddle | `ON_EDGE` | both forward |
| BLACK | BLACK | Drifted into the region | `BIAS_OUT` | turn away from the black |
| white | white | Drifted off into the white | `BIAS_IN` | turn toward the black |
| white | BLACK | Black is under the wrong sensor | `REALIGN` | pivot on the spot |

The remaining states exist because the sensors alone cannot tell you
everything — this is where it stops being a lookup table and becomes a real
state machine:

| State | Why it exists |
|---|---|
| `SEEK` | Both sensors white *and we have never found a region*. Drive straight and hunt. |
| `LOST` | Both sensors white *and we were following an edge a moment ago*. Sweep on the spot to find it again, then open into a widening arc. |
| `IDLE` / `STOPPED` | Parked. |

`SEEK`, `BIAS_IN` and `LOST` all see the identical input `(white, white)` and
all three do something different. **That is the whole point of the lab** — the
response depends on history, not just on the current reading.

The `BIAS_IN → LOST` edge is a *timer*, not a sensor event: a short spell in
the white is a normal wobble along the boundary, a long one means the edge has
genuinely got away from us.

### Transition diagram

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> SEEK: Run pressed

    SEEK --> ON_EDGE: inner=B outer=W
    SEEK --> BIAS_OUT: both black
    SEEK --> REALIGN: inner=W outer=B

    ON_EDGE --> BIAS_OUT: both black
    ON_EDGE --> BIAS_IN: both white
    ON_EDGE --> REALIGN: inner=W outer=B

    BIAS_OUT --> ON_EDGE: inner=B outer=W
    BIAS_OUT --> BIAS_IN: both white
    BIAS_OUT --> REALIGN: inner=W outer=B

    BIAS_IN --> ON_EDGE: inner=B outer=W
    BIAS_IN --> BIAS_OUT: both black
    BIAS_IN --> REALIGN: inner=W outer=B
    BIAS_IN --> LOST: both white > lostTimeout

    REALIGN --> ON_EDGE: inner=B outer=W
    REALIGN --> BIAS_OUT: both black
    REALIGN --> BIAS_IN: both white
    REALIGN --> LOST: timeout

    LOST --> ON_EDGE: inner=B outer=W
    LOST --> BIAS_OUT: both black
    LOST --> REALIGN: inner=W outer=B
    LOST --> SEEK: nothing found, give up
```

Steady-state following is the small cycle
`ON_EDGE ⇄ BIAS_OUT` / `ON_EDGE ⇄ BIAS_IN` — a bang-bang controller that
zig-zags along the boundary. Watch the coloured trail: green where it is
locked on, orange where it cut inside, purple where it slipped outside.

---

## Where the code lives

`edge-follower-sim.html` is split into numbered sections. Section 5 is the lab:

| Section | Contents |
|---|---|
| 1 | `P` — every tunable constant |
| 2 | The world: field canvas, courses, pixel sampling |
| 3 | Differential-drive kinematics |
| 4 | Sensor sampling and hysteresis |
| **5a** | **`nextState()` — the transition function** |
| **5b** | **`motorsFor()` — the output function** |
| 5c | One control tick: read → transition → drive |
| 6–8 | Simulation loop, rendering, UI |

`nextState()` is deliberately written as one explicit `case` per state rather
than a compact table. It is the thing you are meant to edit, and an explicit
switch makes it obvious which state you changed.

The steering helpers in 5b (`turnToward`, `turnAway`, `pivotToward`) are
written in terms of the black side rather than left/right, which is why
flipping the follow side needs no changes to the state machine.

---

## Using the simulator

| Control | |
|---|---|
| <kbd>Space</kbd> | Run / pause |
| <kbd>R</kbd> | Reset the course |
| <kbd>C</kbd> | Clear the trail |
| **Step** | Advance exactly 100 ms — use it to walk through a transition |
| **Paint / Erase** | Drag on the arena to sculpt your own course |
| **Place robot** | Click to drop the robot, drag before releasing to aim it |
| **Speed** | 0.25× for watching a corner, 4× for a long run |

Courses: a smooth **island**, a **ring** (has an inner *and* an outer edge — try
following each), a **peanut** with a concave waist, an **archipelago** of
separate shapes, and a **starfish** with sharp corners in both directions.

### Reading the panel

- **Sensors → inputs** — live readings, with the raw darkness value and which
  sensor is currently the inner one.
- **State machine** — the active state, plus total time spent in each. A
  healthy run is dominated by `ON_EDGE`.
- **Transition log** — every transition with a timestamp and the sensor
  reading that caused it.
- **Run statistics** — `time locked on edge` and `corrections / second` are the
  two numbers to tune against: high lock percentage, low correction rate.

Reference figures after 60 s on each course, at the default settings:

| Course | Locked on edge | Corrections/s |
|---|---|---|
| Island | 76 % | 18 |
| Ring | 83 % | 18 |
| Peanut | 69 % | 23 |
| Starfish | 55 % | 18 |

---

## Tuning

| Parameter | Effect | Failure mode when pushed too far |
|---|---|---|
| **Base speed** | How fast it drives | Too fast and a correction cannot out-turn a corner — it flies off into `LOST` |
| **Sensor lookahead** | How far ahead of the axle the sensors sit | Longer sees corners earlier, but over-steers; shorter reacts late and cuts corners |
| **Sensor half-spacing** | Width of the straddle | Wide gives a fat, stable dead-band but rounds off detail; narrow tracks tightly but chatters |
| **Correction sharpness** | Inner-wheel command during `BIAS_*`, 0 = pivot, 1 = straight | Near 1 it barely steers and drifts away; near 0 it stabs and zig-zags hard |
| **Pivot speed** | Wheel speed during `REALIGN` / `LOST` | Too fast and the sweep skips over the edge between control ticks |
| **Lost timeout** | How long white is tolerated before `LOST` | Too short and every corner triggers a panic sweep; too long and it wanders far from the shape |

The satisfying experiment: set **base speed** to maximum on the *starfish* and
watch it fail at the sharp concave corners, then find the smallest **lookahead**
reduction that fixes it.

---

## Suggested exercises

1. **Trace it by hand.** Pause, put the robot half on a boundary, and use
   **Step** to predict each transition before it happens.
2. **Break the hysteresis.** Set `thHigh` and `thLow` to the same value in
   section 1 and watch the correction rate explode on a shallow boundary.
3. **Delete a state.** Remove `LOST` (route `BIAS_IN` straight back to itself)
   and find a course where the robot never recovers.
4. **Proportional control.** Replace the bang-bang `BIAS_*` outputs in 5b with
   a turn proportional to `inner.raw - outer.raw`, using the analogue darkness
   instead of the thresholded bit. Compare corrections/second.
5. **Corner memory.** Add a `CORNER` state entered when `BIAS_OUT` persists
   past a timeout, which pivots hard instead of arcing. Measure the starfish.
6. **Lap counting.** Add a state that recognises returning to the start pose
   and stops after one full circuit.
7. **Line following.** With **Paint**, draw a thin black line instead of a
   filled region and write a second state machine for it: both sensors white =
   on track, one sensor black = correct toward it, both black = intersection.
   Note how much of the existing machine you can reuse.
8. **Port it.** The transition function is plain logic with no browser
   dependency — move `nextState()` and `motorsFor()` into
   [`esp32 code.ino`](../esp32%20code.ino) and drive real motors with them.

---

## Notes for porting to hardware

- **Angles.** The simulator uses canvas coordinates, where *y* grows downward,
  so a positive heading change looks clockwise and `omega = (vL - vR) / wheelBase`.
  On a robot with a conventional y-up frame the sign flips. This is the single
  most common place to lose an afternoon.
- **Thresholds are per-surface.** `thHigh` / `thLow` are fixed here because the
  simulated floor is perfectly white. On real hardware, calibrate them at
  startup by sweeping across both surfaces and taking the midpoint.
- **Control rate matters.** The machine runs at a fixed 100 Hz here. If your
  loop rate varies, the `lostTimeout` and `realignTimeout` timers must be
  measured in milliseconds (as they are here), never in loop iterations.
