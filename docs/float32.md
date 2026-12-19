# A Float as a C float (`SP_USE_FLOAT32`)

`Float` is a C double, as in CRuby. A target whose FPU has single precision
only (Cortex-M4F, M33, ESP32-S3) does every double in software. There
`-DSP_USE_FLOAT32=1` makes `sp_float`, the runtime's Float, a C float, as
mruby's `MRB_USE_FLOAT32` does (`lib/sp_types.h`). It is a C define, not a
`spinel` option (`spinel -D` defines a Ruby constant): add it to the C flags
of both the runtime sources and the program's C, as a board's build does
([newlib.md](newlib.md)) and `make float32-check` does. The C Spinel writes
is the same either way.

A call of a `<math.h>` function with a float goes to its float version, as
`<tgmath.h>` sends it (`lib/sp_float32_math.h`); the runtime's own double
work (a Bignum's or Rational's conversion, the shortest digits of a float)
stays in double.

It is a choice of the build, as `--int-overflow=wrap` is
([int-overflow.md](int-overflow.md)): the answers are then the float's, not
CRuby's. What differs:

- about 7 digits (`0.1 + 0.2` is `0.3`), integers exact only to 2^24, and
  Infinity past `Float::MAX` (3.4028235e+38); `Float::DIG`, `EPSILON` and
  the others are the float's;
- a Float count of seconds since the epoch is in steps of 128 seconds today
  (`Time#to_f`, `Time.at(1.7e9)`), and Time and Rational nanoseconds of a
  Float have the float's precision; an Integer or a Rational keeps a Time
  exact;
- a Rational, Bignum or BigRational is made a Float through a double, so
  rarely one ulp from the nearest float;
- `rand`'s Float has 24 random bits, not 53;
- a block `step` over a Range of Times steps by the float of a Rational, or
  of an Integer past 2^24 (the compiler holds the step in a Float);
- `Integer#remainder` by an infinite Float of the other sign is NaN, not the
  receiver, and `Integer#fdiv` of an Integer of 192 bits or more is
  Infinity, as the Integer it scales is past the float's range;
- an FFI spec keeps its C type: `:double` is a double, and `:float_array`
  a `const double *`, there a double copy of the Array made for the call
  ([FFI.md](FFI.md)).

An Integer compares with a Float exactly, as in CRuby (`16777217 == 16777216.0`
is false), and a Float prints with the fewest digits that read back as the
same float (`0.1`, not `0.100000001`).

`make float32-check` builds the runtime so and runs `test/float32/`, whose
`.expected` files hold the float's answers.
