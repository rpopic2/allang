# Deferred

- Compile-error tests: a way for `test-all.sh` to check that a file fails with the expected errors.
- `compile_err` takes a `str` in its format, so a message is one call instead of
  `compile_err(...), str_printerr(...)`.
- Diagnostic for running out of callee registers. The first attempt (183fcf5) was reverted:
  don't add an emit interface just for a diagnostic, and report it even when other errors came first.
- Same callee register limit on every CPU: 8, if x86_64 frees rbp.
- Free rbp on x86_64: address stack variables from rsp, then use rbp as a callee register.
  Check first that rsp never moves inside a function body. aarch64 keeps x29 (required on macOS).
- Assignment goes right to left, like other languages.
- String literal to slice (the jsmn-al tests use char literals for now).
- jsmn-al strict mode (non-strict only for now).
- Move jsmn-al out of this repository.

# Known gaps

- aarch64 `emit_mov` splits a big value into `movz`/`movk` only when the register is typed comptime int.
  Since b97cabb a literal in `ret` or a call argument has the expected type, so `ret 0x123456789`
  in a `=> u64` function emits `mov x0, #0x123456789`, which does not assemble.
- aarch64 `add`, `sub` and `cmp` take a 12-bit immediate (optionally `lsl #12`); a larger one is emitted as is.
- x86_64 `cmp`, `add` and `sub` with an immediate over 32 bits are emitted as is
  (`cmp rbx, 0x100000000` does not assemble; the binary backend truncates it).
- A 12-byte struct initializer writes 16 bytes (only padding is overwritten).
- Chained access like `Toks.1.Size` is not supported.
- `i32{[X]}` (cast of a load) is not supported.
- Variadic C calls (`printf`) on macOS arm64 pass arguments in registers instead of on the stack.
