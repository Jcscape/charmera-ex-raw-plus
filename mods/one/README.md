# mods/one

The RAW capture core shared by `mods/raw_probe.c`, kept close to how it was first developed:
offline, against the v008 image, with the native routines run in an instruction interpreter.

- `capture.c`: request layout, buffer markers and states. `prepare()`, `observe()` and
  `export_frame()` are from the offline tests. `raw_probe.c` fills and checks the buffer itself.
- `once.h`: readiness checks, frame waits and `finished_once()`. `once()` is the original
  one-shot sequence. `raw_probe.c` uses a shorter variant (`fast_once()`).
- `route.h`: the normal photo route and `restore_and_check()`, which puts the image processor
  back after a RAW request.
- `cache.h`: cache drain and invalidate around the transfer.
- `pair.c`: `create_new()`, an exclusive-create file open. `bind_pair()` and `save_pair()` are unused.
- `bridge.h`: test-only bridge to the interpreter (MOCK builds).

Addresses are v008 runtime addresses (file offset − 0x200).
