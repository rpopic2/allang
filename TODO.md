# Deferred

- Compile-error tests: a way for `test-all.sh` to check that a file fails with given errors.
- Range-check a literal in `ret`, call arguments and register assignment (`ret 300` in a `=> u8` function).
  The same path emits the literal at the default 4-byte size, so `ret 0x100000000` in a `=> u64` function returns 0.
- Diagnostic for running out of callee registers (the first attempt, 183fcf5, was reverted).
- String literal to slice (jsmn-al tests use char literals for now).
- jsmn-al strict mode (non-strict only for now).
- Move jsmn-al out of this repository.

# Known gaps

- A 12-byte struct initializer writes 16 bytes.
- Chained access like `Toks.1.Size` is not supported.
- `i32{[X]}` (cast of a load) is not supported.
- Variadic C calls (`printf`) on macOS arm64 pass arguments in registers instead of on the stack.
