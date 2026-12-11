# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the default Integer overflow policy raises RangeError.
# A constant expression on the right of `/` or `%` that leaves the word
# raises, as the same expression anywhere else does; it was folded at compile
# time to the wrapped value and answered a wrong number.
def try
  yield
rescue RangeError => e
  puts "RangeError: #{e.message}"
end

try { p 5 % (9223372036854775807 + 1) }
try { p -1 / (9223372036854775807 + 1) }
try { p 7 % (-9223372036854775807 - 2) }
try { p 7 / (3037000500 * 3037000500) }
try { p 7 % (1 << 63) }
try { p 7 % (3 >> -62) }
p 100 % (9223372036854775807 - 1)
p 5 % (-9223372036854775807 - 1)
p -7 / (1 << 2)
p -7 % (4 >> -2)
