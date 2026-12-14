# Review of `ent` 1.4

Audit date: 2026-12-14 (UTC). Commit reviewed: `388d2cc`.
Platform: macOS (Darwin 27.2.0), arm64, Apple clang via `gcc`, built with the
stock `src/Makefile` (`-O3 -Wall`).

Run `sh review/repro.sh` from the repository root, after `(cd src && make)`,
to reproduce every code defect listed below.

## Summary

The statistical core of `ent` is sound. All five published measures were
checked against an independent implementation and match to the last printed
digit, in both byte and bit mode, and the chi-square probability function
agrees with an arbitrary-precision reference to within 4e-9. The regression
suite (`make check`) passes unmodified on arm64, and the build is warning-free
under `-Wall`.

The defects found are at the edges: degenerate inputs produce `nan`, the CSV
output mode contradicts the human-readable output mode, and the command-line
interface reports failure in ways a shell script cannot detect. The
documentation has drifted from the program it describes.

Nothing here affects a normal run on a normal file.

## Confirmed defects

### 1. Empty input yields `nan` and a success exit status

`src/randtest.c:154-180` divides by `totalc` and `cexp`, both zero for an
empty file, and `src/randtest.c:174` divides `inmont` by `mcount`, also zero.

```
$ ent /dev/null
Entropy = 0.000000 bits per byte.

Optimum compression would reduce the size
of this 0 byte file by 100 percent.

Chi square distribution for 0 samples is nan, and randomly
would exceed this value nan percent of the times.

Arithmetic mean value of data bytes is nan (127.5 = random).
Monte Carlo value for Pi is nan (error nan percent).
Serial correlation coefficient is undefined (all values equal!).
$ echo $?
0
```

Two separate problems: the `nan` values themselves, and the exit status of 0,
which tells a calling script the run succeeded. The compression line is also
wrong in its own right -- an empty file cannot be reduced by 100 percent. The
entropy reads 0.000000 only because `nan` fails the `prob[i] > 0.0` test at
`src/randtest.c:166`, so the accumulator is never touched.

Suggested handling: detect `totalc == 0` in `rt_end()` and report the file as
empty rather than computing statistics for it.

### 2. Input shorter than six bytes gives `nan` for Monte Carlo pi

The Monte Carlo estimator consumes `MONTEN` (6) bytes per sample. A file with
fewer than six bytes produces `mcount == 0`, and `src/randtest.c:174` evaluates
`4.0 * (0 / 0)`.

```
$ printf 'abc' > three.bin && ent three.bin | grep Monte
Monte Carlo value for Pi is nan (error nan percent).
```

This is the same division as finding 1, but it bites on non-empty files too,
so it needs its own guard. Related and less severe: any trailing
`length % 6` bytes are silently discarded from this test, which is defensible
but undocumented.

### 3. Terse mode emits the `-100000` sentinel as if it were a measurement

When every input value is identical the serial correlation coefficient is
undefined. `src/randtest.c:142-143` encodes this as the sentinel `-100000`,
and `src/ent.c:277` translates it for human readers. The terse path at
`src/ent.c:210` prints the raw value instead.

```
$ ent const.bin | grep Serial
Serial correlation coefficient is undefined (all values equal!).

$ ent -t const.bin | tail -1
1,1000,0.000000,255000.000000,65.000000,4.000000,-100000.000000
```

This is the most consequential finding. `-t` exists to be consumed by other
programs, and a consumer has no way to distinguish the sentinel from a real
coefficient except by knowing the magic number. Any pipeline that averages,
plots or thresholds this column will silently take `-100000` as data. The
same CSV row carries `nan` for an empty file (finding 1).

Suggested handling: emit an empty field, or `NaN`, for the undefined case, and
document whichever is chosen.

### 4. Typo in the high-probability output branch

`src/ent.c:266` reads "more than than 99.99 percent".

```
$ ent uniform.bin | grep exceed
would exceed this value more than than 99.99 percent of the times.
```

The reason this survived since the branch was written: the regression master
`src/entest.mas` never reaches it. The string "less than 0.01" appears three
times in that file; "more than than" appears zero times. The single test input
(`figures/entitle.png`) cannot exercise the opposite tail, so a test file with
a near-zero chi-square would be worth adding alongside the fix.

### 5. Command-line errors are invisible to scripts

Two related problems at `src/ent.c:130-146`.

An unrecognised option falls into the `'?'` case, which prints the help text
and returns 0:

```
$ ent -z const.bin > /dev/null 2>&1 ; echo $?
0
```

The help text goes to stdout, so `ent -z file > results.txt` writes usage
information into the results file and reports success.

Separately, the "Cannot open file" diagnostic at `src/ent.c:144` is printed
with `printf`, placing it on stdout rather than stderr. The exit status in
that case is 2, which is correct.

Suggested handling: send help-on-error and all diagnostics to stderr, and
return a non-zero status for an unrecognised option.

## Documentation defects

### 6. Sample output in the manual predates the program

`README.md:16-26` and the corresponding block in `src/ent.html` show:

```
Entropy = 7.980627 bits per character.
...
of this 51768 character file by 0 percent.
```

The program says "byte", not "character" (`src/ent.c:171`, `255`, `257`):

```
$ ent src/figures/entitle.png | head -4
Entropy = 7.944368 bits per byte.

Optimum compression would reduce the size
of this 9267 byte file by 0 percent.
```

The same samples print the arithmetic mean to two decimals
(`Arithmetic mean value of data bytes is 125.93`), while `src/ent.c:272` uses
`%1.4f`. The documented output does not match the program.

### 7. Prose errors

- "summing the all the bytes" -- `README.md:80` and `src/ent.html`.
- "Optimum compression would reduce the size..." overstates what is measured.
  The figure is derived from the order-0 symbol entropy, which bounds only
  memoryless symbol-wise coding; it is not an attainable bound for compressors
  that model context. `src/ent.html` concedes this in its Lempel-Ziv
  paragraph, but the headline sentence in the program output does not.

### 8. Knuth citation mixes edition date and ISBN

`README.md:120-122` and `src/ent.html` both give:

> Reading MA: Addison-Wesley, 1969. ISBN 978-0-201-89684-8.

1969 is the first edition; ISBN 978-0-201-89684-8 is the third edition, 1997.
The two cannot both describe one book. This matters because the page
references are edition-specific -- "pp. 35-40" for chi-square and "pp. 64-65"
for serial correlation -- so a reader cannot tell which edition to open.
Worth settling which edition the page numbers refer to and making the year and
the ISBN consistent with it. (The edition of the ISBN was confirmed against
Knuth's own TAOCP page and the publisher's listing; the page numbers were not
checked against either edition.)

### 9. `README.md` lists a reference it never cites

`[Lempel & Ziv]` appears in the reference list at `README.md:124` but nowhere
in the body. `src/ent.html` does cite it, in the paragraph about larger
reading frames; that paragraph was not carried over when the README was
written.

## Verified correct

These were checked and found sound. Recorded so they need not be re-examined.

- **All five statistics.** Entropy, chi-square, arithmetic mean, Monte Carlo
  pi and serial correlation were recomputed in Python from first principles on
  a 60000-byte pseudorandom file and compared with `ent -t` and `ent -bt`.
  All ten values agree to within 2e-6, the resolution of the printed output.
- **`pochisq()`.** Compared against `mpmath`'s regularised incomplete gamma
  function at 50 decimal digits, over 22 points spanning df=1 and df=255,
  including both sides of the `BIGX` branch at chi-square 39.9/40.1 and both
  printing thresholds. Worst absolute error 4.0e-9; no test point changed the
  two-decimal percentage the program prints.
- **Serial correlation formula.** `src/randtest.c:139-146` implements Knuth's
  circular coefficient correctly, including the wraparound term.
- **Bit order in `-b` mode.** `src/ent.c:192-195` walks bits LSB-first while
  `src/randtest.c:84` walks them MSB-first. This is inconsistent but harmless:
  the two counters are independent, bin totals do not depend on order, and only
  `randtest.c`'s order feeds the serial correlation, where it is
  self-consistent.
- **Monte Carlo geometry.** The quarter-circle construction at
  `src/randtest.c:102-108` is correct, and the lattice-versus-area discretisation
  bias is of order 1e-7, far below sampling noise at any practical file size.
- **`make check`.** Passes unmodified on arm64; no floating-point drift from
  the x86_64-generated master.
- **Build.** No warnings under `-O3 -Wall`.

## Minor observations

Not defects, noted for completeness.

- `src/randtest.c:59` stores `incirc = 65535.0 * 65535.0`, which
  `src/randtest.c:64` immediately overwrites. Dead code; the surviving value is
  the correct one.
- `src/randtest.c:156` has a doubled semicolon.
- `src/ent.c:258` truncates the compression percentage toward zero rather than
  rounding, and casts through `(short)` for no evident reason.
- `ccount[]` and `totalc` are `long`, which is 32 bits on LLP64 Windows and
  would overflow at 2 GiB (256 MiB under `-b`). `src/log.txt` records that
  64-bit Unix was verified past 2^32 bytes and that the Win32 path is
  unsupported, so this is latent rather than live.
- `src/ent.c:201` calls `fclose(fp)` unconditionally, closing `stdin` when no
  file argument was given. Harmless immediately before return.
- `rt_add()` is called once per byte from a `fgetc()` loop. Correct, but
  block-buffered reads would be substantially faster on large files.
