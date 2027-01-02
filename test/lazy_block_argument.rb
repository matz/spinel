# A lazy stage given a method's own block parameter, a curried lambda, or a local that holds a Symbol or nil
def maps(e, &b) = e.lazy.map(&b).first(2)
def picks(e, &b) = e.lazy.select(&b).to_a
def drops(e, &b) = e.lazy.reject(&b).take(2).to_a
def skips(e, &b) = e.lazy.drop_while(&b).to_a
def finds(e, &b) = e.lazy.filter_map(&b).first(1)
def flats(e, &b) = e.lazy.flat_map(&b).to_a
def prints(e, &b) = e.lazy.map(&b).each { |v| p v }
def twice(e, &b) = e.lazy.map(&b).map(&b).first(2)
def held(e, &b)
  l = e.lazy.map(&b)
  l.first(1) + l.to_a
end
def inner(e, &b) = maps(e, &b)
def try
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

double = proc { |x| x * 2 }
even = ->(x) { x.even? }
def succ_of(x) = x + 1
try { maps((1..), &double) }
try { maps([1, 2], &method(:succ_of)) }
try { maps([1, 2], &:to_s) }
try { maps([1, 2]) { |x| x - 1 } }
try { maps({ a: 1 }) { |k, v| [v, k] } }
try { picks(1..6, &even) }
try { drops((1..), &even) }
try { skips([1, 2, 1], &proc { |x| x < 2 }) }
try { finds(1..4, &proc { |x| x * 3 if x > 2 }) }
try { flats([1, 2], &proc { |x| [x, x] }) }
prints([1, 2], &double)
try { twice((1..), &double) }
try { inner([3], &double) }
try { held([1, 2], &double) }

# without a block the stage raises where it is made
try { maps([1]) }
try { picks([1]) }
try { flats([1]) }
none = nil
try { [1].lazy.map(&none).to_a }
try { [1].lazy.reject(&none).first(1) }

add = ->(a, b) { a + b }.curry
plus = add[5]
try { (1..).lazy.map(&plus).first(2) }
name = :to_s
try { (1..3).lazy.map(&name).to_a }

# the Proc is read where the chain is made
step = ->(n) { puts "step #{n}"; proc { |x| x + n } }
def source = (puts "source"; [1, 2])
def staged(&b) = source.lazy.map(&b).to_a
try { staged(&step.(3)) }
