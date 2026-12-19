# Fuzzing

MemOptima fuzzes untrusted-input boundaries with opt-in Clang libFuzzer targets. Normal Debug and
Release builds do not enable libFuzzer and remain unchanged.

## Toolchain Requirements

The fuzz preset requires a selected Clang toolchain whose standard library supports C++23
`std::expected` and whose matching compiler-rt installation provides libFuzzer. On Debian or Ubuntu,
use Clang 19 or newer together with the matching `libclang-rt-N-dev` package. An older Clang is only
usable when paired with a standard library that provides C++23 `std::expected`, such as a suitable
libc++ installation.

CMake verifies the compiler, `std::expected`, and libFuzzer flags during configuration. Treat its
configuration result as authoritative when a distribution packages Clang or its standard library
differently.

## Strict JSON parser, evidence records, and terminal text

Configure and build the fuzz preset:

```bash
cmake --preset fuzz
cmake --build --preset fuzz --target memoptima_strict_json_fuzz
cmake --build --preset fuzz --target memoptima_evidence_record_fuzz
cmake --build --preset fuzz --target memoptima_terminal_text_fuzz
```

Run the standard local smoke test for 60 seconds:

```bash
./build/fuzz/tests/fuzz/memoptima_strict_json_fuzz \
  -max_total_time=60 \
  -max_len=65536 \
  -len_control=0 \
  -malloc_limit_mb=512 \
  -dict=tests/fuzz/json.dict \
  build/fuzz/corpus \
  tests/fuzz/corpus/strict_json
```

The target checks semantic invariants as well as crashes and sanitizer findings. A successful strict
parse must match ordinary JSON parsing, survive a strict parse/dump/strict parse round trip, and not
exceed depth 64. An `invalid_json` result requires ordinary parsing to reject the input, while a
`duplicate_key` result requires ordinary parsing to accept it.

The corpus is also executed by ordinary CTest through `memoptima_strict_json_corpus_tests`. Any
minimized input discovered by libFuzzer must be added to `tests/fuzz/corpus/strict_json/` so it
becomes a permanent regression test.

The evidence-record target feeds each input to the public version-1 parser and the internal
validator with version 2 enabled. Both must agree on valid version-1 records. Only the opted-in
validator may accept version 2. Each accepted version-2 sample must decode one memory model per
container and retain that count after canonical serialization and revalidation. The seeds include
a local event counter that contradicts a source failure, alongside the valid mixed-state sample.

Create a separate writable corpus and run the target.

```bash
mkdir -p build/fuzz/corpus
./build/fuzz/tests/fuzz/memoptima_evidence_record_fuzz \
  -max_total_time=60 \
  -max_len=65536 \
  -len_control=0 \
  -malloc_limit_mb=512 \
  -dict=tests/fuzz/json.dict \
  build/fuzz/corpus \
  tests/fuzz/corpus/evidence_record
```

It asserts that a successfully parsed record has canonical JSON which succeeds when parsed again
and represents the same record type. The compiler-independent
`memoptima_evidence_record_corpus_tests` target executes every committed evidence-record seed in
ordinary CTest. The writable `build/fuzz/corpus` directory is intentionally separate from the
committed seed directories: inspect and minimize any newly discovered input before adding it as a
permanent regression case.

The terminal-text target fuzzes `escape_terminal_text` directly:

```bash
./build/fuzz/tests/fuzz/memoptima_terminal_text_fuzz \
  -max_total_time=60 \
  -max_len=65536 \
  -len_control=0 \
  -malloc_limit_mb=512 \
  build/fuzz/corpus \
  tests/fuzz/corpus/terminal_text
```

It verifies that every output is valid UTF-8 and contains no scalar forbidden by the terminal
policy in ADR-063. The invariant uses a test-only policy generated from vendored Unicode 16.0.0
data rather than the implementation's range table. Its `memoptima_terminal_text_corpus_tests`
CTest target executes every committed seed.

The fuzz preset requires Clang and verifies support for the required libFuzzer flags during CMake
configuration. Scheduled longer fuzzing is deferred; it must not block normal pull-request checks.
