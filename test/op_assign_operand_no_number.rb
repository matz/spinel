# `x OP= v` on an Integer, Float or Bignum slot with an operand that has no
# number in it raises the TypeError the binary operator raises: a failed
# coerce for the arithmetic and &, | and ^, a failed conversion for a shift.
# The slot keeps its value.

def t
  yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

x = 5
t { x += "s" }
t { x -= :a }
t { x *= nil }
t { x /= "s" }
t { x %= "s" }
t { x **= "s" }
t { x |= "s" }
t { x &= true }
t { x ^= [1] }
t { x |= 1.5 }
t { x <<= "s" }
t { x >>= nil }
t { x += 1..2 }
t { x |= Integer }
p x

f = 5.0
t { f += "s" }
t { f /= :a }
t { f **= "s" }
t { f %= "s" }
t { f -= false }
p f

b = 2**70
t { b += "s" }
t { b |= "s" }
t { b <<= "s" }
p b

$g = 5
t { $g |= "s" }
t { $g += "s" }
p $g

def m(a) = a
y = 7
t { y |= m("s") }
t { y -= m({}) }
p y
