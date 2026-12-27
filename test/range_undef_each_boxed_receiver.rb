# With Range#each undefined, a Range held boxed answers the Enumerable
# methods that walk it with NoMethodError, as a Range local does; sum with
# Integer endpoints and an Integer seed needs no each.
class Range
  undef each
end

def b(x) = [x, 1][0]
def y(v) = yield(v)

def try
  p yield
rescue NoMethodError => e
  p [e.class, e.name]
end

def seed(v)
  puts "seed #{v}"
  v
end

try { b(1..3).sum(0.0) }
try { b(1..3).sum(1) }
try { b(1..3).sum }
try { b(1..3).sum(b(0.0)) }
try { b(1..3).sum(seed(2)) }
try { b(1..3).sum(seed(0.5)) }
try { b(1.0..3).sum }
try { b(1..3).map { _1 } }
try { y(1..3) { |v| v }.sum(y(0.0) { |v| v }) }
try { b([1, 2]).sum(0.0) }
try { b([1, 2]).map { _1 * 2 } }
try { b(1..3).size }
