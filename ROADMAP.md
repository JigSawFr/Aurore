# Roadmap

Where Aurore is going, and the ideas waiting for a decision. Nothing here is a
promise or a date: it is a list to pick from, most useful first in each
section. To propose something, open a
[feature request](https://github.com/boreale-labs/Aurore/issues/new/choose); to
take something on, say so in an issue first.

The goal stays the same: a Switch-like interface for your app, on every
screen, that an app can bend to its needs without forking it. What exists
today is in the [README](README.md) and the [documentation](docs/getting-started.md).

## Ready to build

No unknown left; only code. One pull request each, in this order.

- **Hooks, everywhere.** `docs/hooks.md` describes what an app can plug into
  the core. Next, in steps: lifecycle and system events; input filters,
  navigation guards and transitions; log sinks, notices and sound; per-subtree
  style overrides; asset and translation resolvers; view factories; more
  Cadran extension points; inspector panels and profiler counters. Each hook
  costs nothing when nobody uses it, and is tested for that.
- **Forks and upstream.** Keep picking fixes and features from
  [xfangfang/borealis](https://github.com/xfangfang/borealis) and the other
  forks, each commit keeping its author and its `cherry picked from` line.
- **A quieter log.** Fewer lines at the same level on a busy screen, with a
  test that counts them, so a long list does not drown the journal.

## Waiting on a device

These need a run on the real hardware before they can be called done.

- **Nintendo Switch 2 (beta).** The platform builds; it still has to be run on
  a console, with the touch screen, the Joy-Con 2 mouse and the clock checked.
- **LG webOS TV.** Check the Magic Remote's buttons and pointer, and the
  surface size on a Full HD TV.
- **New 3DS.** The port builds; it has not been tried on a console yet.
- **Android and iOS.** The SDL3 build on a device.

## Ideas

Interesting, not yet decided.

- **Xbox.** A port was studied; nothing is built, and the store and licensing
  routes are not settled.
- **A Switch overlay mode.** A design note exists in [docs/overlay.md](docs/overlay.md);
  it is not built.
- **More component and look recipes** in the documentation, one per thing
  people ask for.
