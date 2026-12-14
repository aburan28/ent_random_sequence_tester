# Review of `ent` 1.4

Audit date: 2026-12-14 (UTC), in two passes. Commit reviewed: `388d2cc`.
Platform: macOS (Darwin 27.2.0), arm64, Apple clang via `gcc`, built with the
stock `src/Makefile` (`-O3 -Wall`).

Run `sh review/repro.sh` from the repository root, after `(cd src && make)`,
to reproduce the code defects listed below (findings 1 to 5, 10 and 11).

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

A second pass, recorded under its own heading below, added twelve findings.
The ones that matter are a read error being taken for end of file, a
floating-point test that misfires on arm64, and guidance in the manual that
labels one good file in five as suspect.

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
document whichever is chosen. See also finding 11: on some builds the
undefined case is not detected at all for large inputs.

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

## Second pass

A second, independent audit was run the same day by a different model
(Claude Fable 5.2) from the source alone, with the list above marked as
already known. Each finding below was then reproduced separately before being
recorded here, unless marked otherwise. Numbering continues from the first
pass. None is severe; 10 to 13 are the ones worth acting on.

### 10. A read error is treated as end of file

The read loop at `src/ent.c:180` stops when `fgetc()` returns `EOF` and never
calls `ferror()`. Input that cannot be read is indistinguishable from input
that has ended.

```
$ mkdir adir && ent adir | head -1 ; echo $?
Entropy = 0.000000 bits per byte.
0
```

A probe running the same loop on the same directory reports
`read 0 bytes, ferror=1 (Is a directory)`. A closed standard input
(`ent -t <&-`) behaves the same way.

The more serious form is a stream that fails part-way: the statistics for the
bytes that did arrive are printed as though they described the whole input,
with exit status 0. The second pass reproduced this by sending 6000 bytes over
a socket and resetting it; that case was not re-run for this document.

Suggested handling: test `ferror(fp)` after the loop, report the error on
standard error and exit non-zero without printing results.

### 11. The "all values equal" test fails when the compiler fuses multiply and add

`src/randtest.c:141-142` decides that the serial correlation coefficient is
undefined by testing a floating-point difference for exact equality with zero:

```c
scc = totalc * scct3 - scct2;
if (scc == 0.0) {
```

With the stock flags on arm64 the compiler contracts this to a fused
multiply-subtract, which uses the exact product on one side and the rounded
`scct2` on the other. Once `scct2` is too large to be exact the difference is
no longer zero, and a constant file is given a correlation of exactly 1:

```
$ ent ff_372182.bin | tail -1        # 372,182 bytes of 0xFF
Serial correlation coefficient is undefined (all values equal!).

$ ent ff_372183.bin | tail -1        # one byte more
Serial correlation coefficient is 1.000000 (totally uncorrelated = 0.0).
```

Rebuilding the same source with `-ffp-contract=off` restores "undefined" at
every size tried. The threshold depends on the byte value because it is the
first size at which the square of the sum is above 2^53 and cannot be held
exactly in a double: 372,183 bytes for 0xFF, and
according to the second pass 1,460,097 bytes for `A` and 94,906,267 bytes of
0xFF in bit mode (those two were not re-run here).

Not checked: other platforms. The same contraction is the default for GCC on
several non-x86 targets, and x86-64 builds are unaffected unless FMA
instructions are enabled.

This interacts with finding 3. Any fix that keeps the `scc == 0.0` test
inherits the fault, whatever it prints in the undefined case. A test that
cannot be perturbed is available for free: the input is constant exactly when
one of the `ccount[]` bins equals `totalc`.

### 12. The manual's chi-square bands condemn one good file in five

`README.md:46-53` and the matching text in `src/ent.html`:

> If the percentage is greater than 99% or less than 1%, the sequence is
> almost certainly not random. If the percentage is between 99% and 95% or
> between 1% and 5%, the sequence is suspect. Percentages between 90% and 95%
> and 5% and 10% indicate the sequence is "almost suspect".

For a perfect random source the percentage is itself uniformly distributed, so
these bands are hit 2%, 8% and 10% of the time: one file in fifty is "almost
certainly not random" and one in five draws some adverse label. The second
pass measured this on 2000 files of 100,000 bytes from `/dev/urandom` and
counted 44, 164 and 199 in the three bands.

The manual cites Knuth for the test. As recalled, and not checked against the
text by either pass, Knuth applies these bands across at least three runs on
different data and looks at how many are suspect. The manual applies them to
a single run, and then does so itself: the Park and Miller generator is judged "sufficiently non-random to
cause concern" on one result of 97.53%, which a true random source equals or
exceeds about one time in twenty.

Suggested handling: say that a single result in the outer bands is weak
evidence, give the false-alarm rates, and recommend repeating the test on
independent samples.

### 13. Entropy and "optimum compression" are biased low for short input

`src/randtest.c:158-169` estimates entropy from observed frequencies, which
underestimates it when the sample is small relative to the 256 bins. Neither
the program nor the manual says so. On input from `/dev/urandom`:

| Bytes | Entropy reported | "Optimum compression" |
|---|---|---|
| 32 | 5.000000 | 37 percent |
| 100 | 6.288758 | 21 percent |
| 1,000 | 7.808941 | 2 percent |
| 10,000 | 7.981218 | 0 percent |

A user testing a 32-byte key is told it can be compressed by more than a
third. The shortfall for random data is about 255 / (2 N ln 2) bits once N is
well above 256, which is 0.18 bits at 1000 bytes. The estimator is the
standard one; the defect is that the output presents it without qualification
at sizes where it means little.

### 14. Examples in the manual that the program cannot produce

- `README.md:74-75` gives chi-square 249.51 as exceeded "40.98 percent of the
  times". With 255 degrees of freedom 249.51 is exceeded 58.52% of the time,
  by `pochisq()` and by scipy alike; 40.98% belongs to 259.51. One digit of
  the example is wrong.
- `README.md:64-65` pairs 212.53 with 97.53 percent; the program would print
  97.54.
- The sample report gives Monte Carlo pi as 3.169834647 for a 51768-byte file.
  Six-byte groups give 8628 samples, and no whole number of hits out of 8628
  yields that value. Four-byte groups give 12942 samples, and 10256 hits
  yields it exactly. The sample predates the change to 24-bit co-ordinates.
- `README.md:36-38` says the program's C source has entropy of about 4.9 bits
  and would compress by 38%. `ent src/ent.c` reports 4.276779 bits and 46
  percent.

### 15. Other statements in the manual that do not match the program

- **Monte Carlo geometry.** `README.md:89` describes a circle inscribed in the
  square and a distance "less than" the radius. The code tests a quarter
  circle centred on the corner with `<=` (`src/randtest.c:102-108`). The value
  of pi is unaffected, but the consequence is not what the description
  suggests: any file of 7-bit text has every co-ordinate in the lower half of
  the range, every point falls inside, and the result is exactly 4.000000000.
- **`-b`.** `src/ent.html` says of `-b` that "Statistics reported reflect the
  properties of the bitstream". The Monte Carlo value is still computed from
  whole bytes and is identical with and without the option.
- **Licence.** `src/ent.html` says the software is in the public domain;
  `README.md` and `LICENSE.md` say Creative Commons Attribution-ShareAlike.
- **Download.** `src/ent.html` links `ent.tar.gz`; `make dist` produces
  `ent-1.4.tar.gz`.

### 16. Terse output omits the chi-square probability

`src/ent.c:207-217` prints the terse record before `pochisq()` is called, so
the one figure the manual tells the reader to interpret is absent from the
machine-readable output and must be recomputed by the consumer.

Related: the mean, Monte Carlo pi and serial correlation are printed with no
indication of how far from the ideal is ordinary. For N random bytes the
standard deviations are 73.9 / sqrt(N) for the mean, 1.642 / sqrt(N / 6) for
pi and 1 / sqrt(N) for the correlation.

### 17. `make check` cannot fail

`src/Makefile:45-48` prints "Regression test failed" when the output differs
from the master, but the recipe's exit status is that of the `echo`:

```
$ sed -i '' '1s/^/X/' entest.mas && make check ; echo $?
...
** ent:  Regression test failed. **
0
```

A script or CI job that runs `make check` will never see a failure.

### 18. Makefile dependencies and targets

- `src/Makefile:13` makes `ent.c` depend on the headers, which rebuilds
  nothing. After `touch randtest.h iso8859.h`, `make` answers
  "`ent' is up to date."
- `DISTFILES` omits `log.txt`, so the change log is not in the distribution.
- `make clean` applies `rm -f` to `$(DISTNAME)`, which is a directory when a
  `make dist` has been interrupted. (From the source; not run.)

### 19. `-c` writes bytes that are not valid UTF-8

`src/ent.c:233-243` prints byte values 0xA0 to 0xFF as raw Latin-1 characters.
On a UTF-8 terminal, or through any UTF-8 text tool, the table is malformed:
`ent -c all256.bin | iconv -f UTF-8 -t UTF-8` fails.

### 20. Command-line details

- `ent file -b` reports "Duplicate file name." where `getopt()` does not
  permute its arguments (macOS and the BSDs).
- `-v`, `-?` and upper-case forms of every option are accepted but not
  documented.
- The `_WIN32` stand-in for `getopt()` silently skips a lone `-` and treats
  `--` as an unknown option. (The first was observed with the stand-in
  compiled on macOS; the second is from the source.)

### 21. `iso8859.h` casts its argument in some macros and not others

`isISOalpha`, `isISOupper` and `isISOlower` cast to `unsigned char`;
`isISOprint` and the `0xA0` comparison in `isISOspace` do not
(`src/iso8859.h:6,10`). `ent` only passes values from 0 to 255, so nothing
goes wrong here, but with a plain `char` argument the macros would disagree
about the same character. (From the source and the second pass's probe; not
re-run.)

### Suspected, not established

- Finding 11 on Linux aarch64, ppc64le, riscv64 and s390x, and on x86-64 with
  FMA enabled.
- Whether the page numbers in the Knuth citation (finding 8) fit the 1969
  edition. The second pass believes so from memory; neither pass checked.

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

The second pass confirmed the first three items with its own reference
implementation and added the following, which were not re-run for this
document:

- All five statistics with `-f` as well as without, and every count in the
  `-c` table, in byte and bit mode.
- `pochisq()` from 1 to 400 degrees of freedom and chi-square from 1e-12 to
  1e4: worst absolute error 9.4e-9, no NaN or negative result.
- Inputs past 2^32 bytes and 2^32 bits on LP64 give the exact analytic answer
  for a known pattern.
- `-f` folding agrees with Latin-1 lower-casing for all 256 byte values.
- AddressSanitizer and UndefinedBehaviorSanitizer are clean on non-empty
  input.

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
