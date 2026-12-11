# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# `>>` by a negative literal count shifts left, and raises where the result
# leaves the word, as the same count in a variable does; it wrapped silently.
def try
  yield
rescue RangeError => e
  puts "RangeError: #{e.message}"
end

try { p 9223372036854775807 >> -3 }
try { p 4611686018427387904 >> -1 }
try { p 1 >> -64 }
x = 4611686018427387904
try { x >>= -1 }
p x
p 5 >> -2
p -5 >> -2
p 0 >> -100
p 9223372036854775807 << -3
p 1 << -70
