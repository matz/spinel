# An Integer's &, | and ^ with an operand that has no number in it raise, so
# a receiver that is never nil answers nothing: the call's value is used as
# the Integer any other failing operator gives, and reaching a later
# operation, a method or a container still raises the TypeError. A receiver
# that may be nil answers nil's own boolean.

def t
  yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

t { y = 5 | "s"; p y + 1 }
t { p((5 & "s") * 2) }
t { p (5 ^ "s") + 1 }
t { p((5 | :a).to_s) }
t { a = [5 & nil, 1]; p a.max }
t { n = 3; p((n | [1]) - 1) }
t { p((5 ^ 1.5) / 2) }

def bits(v) = (6 | v) + 1
t { p bits(1) }
t { p bits("s") }

x = [1][ARGV.size]
p x
x = nil if ARGV.size == 0
p(x & true)
p(x | "s")
p(x ^ nil)
