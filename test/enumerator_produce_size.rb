# Enumerator.produce (Ruby 4.0): default Float::INFINITY size, size: keyword, 0-arg form.
e1 = Enumerator.produce(1) { |n| n + 1 }
p e1.size
p e1.take(4)

e2 = Enumerator.produce(1, size: 5) { |n| n + 1 }
p e2.size
p e2.take(3)

e3 = Enumerator.produce(1, size: nil) { |n| n + 1 }
p e3.size

n = 7
e4 = Enumerator.produce(1, size: -> { n }) { |x| x * 2 }
p e4.size
n = 9
p e4.size

e5 = Enumerator.produce(1, size: Float::INFINITY, &:succ)
p e5.size
p e5.take(4)

e6 = Enumerator.produce(1, &:succ)
p e6.size
p e6.take(3)

e7 = Enumerator.produce { |x| (x || 0) + 1 }
p e7.size
p e7.take(4)

e8 = Enumerator.produce(size: 3) { 42 }
p e8.size
p e8.take(3)

e9 = Enumerator.produce(1) { |x| raise StopIteration if x >= 3; x + 1 }
p e9.to_a

e10 = Enumerator.produce(nil) { |x| x.nil? ? 1 : x + 1 }
p e10.take(4)

e11 = ::Enumerator.produce(10, size: 2) { |x| x - 1 }
p e11.size
p e11.take(2)

# an empty block answers nil
p Enumerator.produce(1) {}.take(3)
p Enumerator.produce {}.take(2)
p Enumerator.produce(size: 1) {}.size

# parameters that the newly read forms take
p Enumerator.produce { it.to_i + 1 }.take(2)

# each round of a newly read form has its own block variables
kept = []
Enumerator.produce { |x| z = x.to_i + 10; kept << -> { [x, z] }; x.to_i + 1 }.take(3)
p kept.map(&:call)
seen = []
Enumerator.produce(size: 3) { |x; y| seen << y.inspect; y = 5; x.to_i + 1 }.take(3)
p seen
seen.clear
Enumerator.produce { |x| seen << defined?(q).inspect; q = 1; x.to_i + q }.take(3)
p seen
seen.clear
Enumerator.produce { |x| n = 1 if x.to_i == 1; seen << n.inspect; x.to_i + 1 }.take(3)
p seen
x = 100
p Enumerator.produce { |x| x.to_i + 1 }.take(2), x

# a block that uses the method's own block, and a newly read form with several
# parameters, run right or are refused with NoMethodError
def by_yield = Enumerator.produce(1, size: 9) { |x| yield(x) }.first(2) == [1, 8]
def by_given = Enumerator.produce(1, size: 9) { |x| block_given? ? x + 1 : x + 5 }.first(2) == [1, 6]
def by_defined = Enumerator.produce(1, size: 9) { |x| defined?(yield) ? x + 1 : x + 5 }.first(2) == [1, 6]
def right
  yield
rescue NoMethodError
  true
end
p right { by_yield { |x| x + 7 } }
p right { by_given }
p right { by_defined }
p right { Enumerator.produce(1, size: 2) { |a, b| [a, b] }.take(2) == [1, [1, nil]] }
def by_named(&b) = Enumerator.produce(1, size: 9) { |x| b.call(x) }.first(2)
p by_named { |x| x + 7 }
