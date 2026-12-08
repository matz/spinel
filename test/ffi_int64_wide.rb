# spinel: not-cruby -- ffi_func is Spinel's own; the answers are the ffi gem's.
# spinel: wasm
# An ffi_func :int64 (and :long_long) is int64_t and a :uint64 (and
# :ulong_long) uint64_t on every target, and a value crosses at all 64 bits
# both ways. On a 32-bit target the Integer is 32 bits: an :int64 answer past
# it is a Bignum, as is a :uint64 one past 2**63-1 anywhere, and an argument
# past it (a Bignum, or one such answer handed back) passes whole. A value
# past the C type is the ffi gem's RangeError. Before, a 32-bit target cut
# the answer to its low word.
module W
  ffi_source <<~'C'
    #include <stdint.h>
    int64_t i64_twice(int64_t x) { return x * 2; }
    int64_t i64_id(int64_t x) { return x; }
    uint64_t u64_id(uint64_t x) { return x; }
    uint64_t u64_max(void) { return UINT64_MAX; }
    int64_t i64_min(void) { return INT64_MIN; }
    int64_t i64_sum(int64_t a, int64_t b) { return a + b; }
    int64_t ll_id(int64_t x) { return x; }
    uint64_t ull_id(uint64_t x) { return x; }
    #include <stdarg.h>
    uint64_t va_last(int n, ...) {
      va_list ap; long long r = 0;
      va_start(ap, n);
      for (int i = 0; i < n; i++) r = va_arg(ap, long long);
      va_end(ap);
      return (uint64_t)r;
    }
  C
  ffi_func :i64_twice, [:int64], :int64
  ffi_func :i64_id, [:int64], :int64
  ffi_func :u64_id, [:uint64], :uint64
  ffi_func :u64_max, [], :uint64
  ffi_func :i64_min, [], :int64
  ffi_func :i64_sum, [:int64, :int64], :int64
  ffi_func :ll_id, [:long_long], :long_long
  ffi_func :ull_id, [:ulong_long], :ulong_long
  ffi_func :va_last, [:int, :varargs], :uint64
end

# The answer past 32 bits, the repro's shape, and a small one.
puts W.i64_twice(1_500_000_000)
puts W.i64_twice(-1_500_000_001)
puts W.i64_twice(21)
puts W.i64_twice(21).class

# An argument past 32 bits: a literal, a sum of two, and the extremes.
puts W.i64_id(5_000_000_000)
puts W.i64_sum(4_000_000_000, -1)
puts W.i64_id(2**63 - 1)
puts W.i64_id(-(2**63))
puts W.i64_min

# An answer handed on through a method parameter, and arithmetic on it.
def through(n)
  W.i64_id(n)
end
big = W.i64_twice(1_500_000_000)
puts through(big)
puts through(7)
puts big + 1
puts big > 2_999_999_999
puts big == 3_000_000_000

# A Float argument is truncated, as a C integer takes it.
puts W.i64_id(3.0e9)
puts W.u64_id(1.0e19)

# :uint64 keeps its top half: past 2**63-1 it is a Bignum.
puts W.u64_max
puts W.u64_id(2**64 - 1)
puts W.u64_id(2**63)
puts W.u64_id(-1)
puts W.u64_id(7)

# The ffi gem's spellings of the same two types.
puts W.ll_id(-6_000_000_000)
puts W.ull_id(2**64 - 2)

# A value past the C type's range is a RangeError, not its low 64 bits.
[2**63, -(2**63) - 1].each do |too_big|
  begin
    W.i64_id(too_big)
    puts "no raise"
  rescue RangeError => e
    puts "RangeError: #{e.message}"
  end
end
[2**64, -(2**63) - 1].each do |too_wide|
  begin
    W.u64_id(too_wide)
    puts "no raise"
  rescue RangeError => e
    puts "RangeError: #{e.message}"
  end
end

# A boxed answer as an extra argument of a variadic function goes as a
# long long. (A :uint64 answer is boxed on every target.)
puts W.va_last(1, W.u64_max)
wide = W.u64_id(9_223_372_036_854_775_808)
puts W.va_last(2, W.u64_id(3_000_000_000), wide)
mixed = [W.u64_max, "text"]
begin
  W.va_last(1, mixed[1])
rescue TypeError => e
  puts e.message
end
