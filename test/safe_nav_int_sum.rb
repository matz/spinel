# sum through the safe-navigation operator on Integers (and a Range) that
# cannot be nil answers the plain sum, wrapped as the guard's value.
v = [1, 2]
p v&.sum
p v&.sum { |x| x * 2 }
p v&.sum(10) { |x| x }
x = v&.sum { |x| x }
p x
r = 1..3
p r&.sum { |x| x }
p r&.sum
def probe(v) = v&.sum { |x| x }
p probe([1, 2, 4, 5])
def probe2(v) = v&.sum
p probe2([1, 2]), probe2(nil)
f = [1.5, 2.0]
p f&.sum { |x| x }, f&.sum
p [1, 2]&.sum(0.5)
