# BigDecimal.mode (the exception flags and the rounding mode),
# BigDecimal.limit, the save_* blocks and round(half:): where each
# exception raises, with CRuby's two message forms, and which operations
# the rounding mode and the limit reach.
require "bigdecimal/util"

def t
  yield
rescue => e
  "#{e.class}: #{e.message}"
end

B = BigDecimal
I = B::INFINITY
N = B::NAN
def b(x) = BigDecimal(x)

p [B.mode(B::EXCEPTION_ALL), B.mode(B::ROUND_MODE), B.limit, B.mode(B::EXCEPTION_NaN), B.mode(B::EXCEPTION_INFINITY), B.mode(B::EXCEPTION_ZERODIVIDE)]
p [B::EXCEPTION_ALL, B::EXCEPTION_NaN, B::EXCEPTION_INFINITY, B::EXCEPTION_UNDERFLOW, B::EXCEPTION_OVERFLOW, B::EXCEPTION_ZERODIVIDE, B::ROUND_MODE, B::BASE]

puts "-- EXCEPTION_INFINITY"
p B.mode(B::EXCEPTION_INFINITY, true)
[["1+I", -> { b(1) + I }], ["I-1", -> { I - 1 }], ["1-I", -> { b(1) - I }], ["I*2", -> { I * 2 }], ["2*I", -> { b(2) * I }],
 ["I/2", -> { I / 2 }], ["2/I", -> { b(2) / I }], ["1/0", -> { b(1) / 0 }], ["-1/0", -> { b(-1) / 0 }],
 ["I.add(1,3)", -> { I.add(1, 3) }], ["I.mult(2,3)", -> { I.mult(2, 3) }], ["I.div(2,3)", -> { I.div(2, 3) }],
 ["1.div(0,3)", -> { b(1).div(0, 3) }], ["I.round(1)", -> { I.round(1) }], ["I.abs", -> { I.abs }], ["-I", -> { -I }], ["+I", -> { +I }],
 ["I.fix", -> { I.fix }], ["I.frac", -> { I.frac }], ["I.sqrt(2)", -> { I.sqrt(2) }], ["I**2", -> { I ** 2 }], ["I%2", -> { I % 2 }],
 ["I.to_f", -> { I.to_f }], ["I<=>1", -> { I <=> 1 }], ["I==I", -> { I == I }], ["B('Infinity')", -> { b("Infinity") }],
 ["B(Float::INFINITY)", -> { BigDecimal(Float::INFINITY) }], ["'Infinity'.to_d", -> { "Infinity".to_d }],
 ["1+Float::INFINITY", -> { b(1) + Float::INFINITY }], ["I.nonzero?", -> { I.nonzero? }], ["I.to_s", -> { I.to_s }],
 ["1.quo(0)", -> { b(1).quo(0) }], ["I.truncate(1)", -> { I.truncate(1) }], ["2**I", -> { b(2) ** I }],
 ["exp(I)", -> { BigMath.exp(I, 10) }], ["log(0)", -> { BigMath.log(b(0), 10) }]].each { |n, f| puts "#{n}: #{t { f.call }}" }
B.mode(B::EXCEPTION_INFINITY, false)

puts "-- EXCEPTION_NaN"
p B.mode(B::EXCEPTION_NaN, true)
[["N+1", -> { N + 1 }], ["1+N", -> { b(1) + N }], ["N*0", -> { N * 0 }], ["I*0", -> { I * 0 }], ["I-I", -> { I - I }],
 ["0/0", -> { b(0) / 0 }], ["I/I", -> { I / I }], ["N/1", -> { N / 1 }], ["1/N", -> { b(1) / N }], ["N.abs", -> { N.abs }],
 ["-N", -> { -N }], ["N.round(1)", -> { N.round(1) }], ["N.fix", -> { N.fix }], ["N%1", -> { N % 1 }], ["I%1", -> { I % 1 }],
 ["N.divmod(1)", -> { N.divmod(1) }], ["N.add(1,2)", -> { N.add(1, 2) }], ["0.div(0,2)", -> { b(0).div(0, 2) }],
 ["N**2", -> { N ** 2 }], ["N.sqrt(2)", -> { N.sqrt(2) }], ["B('NaN')", -> { b("NaN") }], ["1+Float::NAN", -> { b(1) + Float::NAN }],
 ["N.to_s", -> { N.to_s }], ["N==N", -> { N == N }], ["N<1", -> { N < 1 }], ["N.remainder(1)", -> { N.remainder(1) }],
 ["N.quo(1)", -> { N.quo(1) }], ["+N", -> { +N }], ["N.mult(1,2)", -> { N.mult(1, 2) }], ["log(N)", -> { BigMath.log(N, 10) }]].each { |n, f| puts "#{n}: #{t { f.call }}" }
B.mode(B::EXCEPTION_NaN, false)

puts "-- EXCEPTION_ZERODIVIDE"
p B.mode(B::EXCEPTION_ZERODIVIDE, true)
[["1/0", -> { b(1) / 0 }], ["0/0", -> { b(0) / 0 }], ["1/-0", -> { b(1) / b("-0") }], ["1.div(0,2)", -> { b(1).div(0, 2) }],
 ["1.quo(0)", -> { b(1).quo(0) }], ["I/0", -> { I / 0 }], ["N/0", -> { N / 0 }], ["1.div(0)", -> { b(1).div(0) }],
 ["0**-1", -> { b(0) ** -1 }], ["1/0.0", -> { b(1) / 0.0 }]].each { |n, f| puts "#{n}: #{t { f.call }}" }
B.mode(B::EXCEPTION_ZERODIVIDE, false)

puts "-- setting"
p [t { B.mode(0) }, t { B.mode(512, true) }, t { B.mode(512) }, B.mode(256 | 2), B.mode(-1)]
# a selector meeting EXCEPTION_ALL with no writable bit reads or writes the
# flags, and a read answers every flag, not only the selected ones
B.mode(B::EXCEPTION_INFINITY, true)
p [B.mode(B::EXCEPTION_NaN), B.mode(8), B.mode(8, false), B.mode(32, true), B.mode(0x101)]
B.mode(B::EXCEPTION_INFINITY, false)
B.save_exception_mode do
  B.mode(B::EXCEPTION_NaN, true)
  p [t { BigDecimal(N) }, BigDecimal(b("1.5"))]
  B.mode(B::EXCEPTION_INFINITY, true)
  p t { BigDecimal(I) }
end
p [t { B.mode(B::EXCEPTION_NaN, 1) }, B.mode(B::EXCEPTION_NaN, nil), B.mode(999), B.mode(999, true), B.mode(B::EXCEPTION_ALL, true), B.mode(B::EXCEPTION_ALL, false)]
p [B.save_exception_mode { B.mode(B::EXCEPTION_NaN, true); B.mode(B::EXCEPTION_ALL) }, B.mode(B::EXCEPTION_ALL)]

puts "-- ROUND_MODE"
p [B.mode(B::ROUND_MODE, :half_even), B.mode(B::ROUND_MODE), b("2.5").round, b("2.5").round(0), b("0.125").round(2), b(2).div(3, 1),
   b("0.125").add(0, 2), b(1) / 3, b(2) / 3, b("2.5").floor, b("2.5").truncate(0), b("3.5").round]
p [B.mode(B::ROUND_MODE, B::ROUND_FLOOR), b(-1) / 3, b("2.55").round(1), t { b(-2).sqrt(0) }, B.mode(B::ROUND_MODE)]
p [t { B.mode(B::ROUND_MODE, 99) }, t { B.mode(B::ROUND_MODE, :foo) }, B.mode(B::ROUND_MODE, nil), B.mode(B::ROUND_MODE)]
p [B.mode(B::ROUND_MODE, :up), b(2) / 3, b("1.21").round(1), b(1).add(b("0.0001"), 2), b(10).sqrt(5), b(2) ** b("0.5")]
p [B.mode(B::ROUND_MODE, :half_up), B.save_rounding_mode { B.mode(B::ROUND_MODE, :up); b(1) / 3 }, B.mode(B::ROUND_MODE)]
[:up, :down, :truncate, :half_up, :default, :half_down, :ceiling, :ceil, :floor, :half_even, :banker, 1, 2, 3, 4, 5, 6, 7].each do |m|
  B.save_rounding_mode do
    B.mode(B::ROUND_MODE, m)
    p [m, B.mode(B::ROUND_MODE), b("-2.5").round, b("2.5").round, b("2.45").round(1), b(-7) / 3]
  end
end

puts "-- limit"
p [B.limit(5), B.limit, b(1) / 3, b("1.23456789") + 0, b("1.23456789") * 1, b("123456789"), b("1.23456789"),
   b(1).add(b("0.00001"), 10), b("1.23456789") - 0, -b("1.23456789"), b("1.23456789").abs, b("1.23456789").round(7),
   b("123456789") % 7, b("123456789").divmod(b("0.7")), b("1.2345678") <=> b("1.2345679"), b(2).sqrt(0), b(2) ** 30]
p [B.limit(0), B.save_limit { B.limit(3); b(2) / 3 }, B.limit, t { B.limit(-1) }, B.limit(nil), BigMath.log(b(2), 10)]
p [B.save_limit { B.limit(4); [b(2) ** 10, BigMath.log(b(3), 8), b("0.5") ** 3, b(5).div(3, 7)] }, B.limit]

puts "-- round(half:)"
p [b("2.5").round(half: :even), b("2.5").round(half: :down), b("2.5").round(half: :up), b("-2.5").round(half: :even),
   t { b("2.5").round(half: :foo) }, b("2.55").round(1, half: :even), b("2.5").round(half: nil), b("2.5").round(half: "EVEN"),
   b("2.25").round(1, half: :down), b("2.35").round(1, half: :even), t { b("2.5").round(1, :up, half: :even) }]
