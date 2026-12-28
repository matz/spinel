# each_with_object(memo) with its elements counted: the memo is the answer.
p %w[a b c].each_with_object({}).with_index { |(s, h), i| h[s] = i }
p [5, 6].each_with_object([]).with_index(1) { |(x, acc), i| acc << x * i }
p [5, 6].each_with_object([]).each_with_index { |(x, acc), i| acc << [x, i] }
p({ a: 1, b: 2 }.each_with_object({}).with_index { |((k, v), h), i| h[k] = v + i })
p [5, 6].each_with_object([]).with_index(2) { |pair, i| pair[1] << pair[0] + i }
p [5, 6].each.with_object([]).with_index { |(x, acc), i| acc << x + i }
p [5, 6].each_with_index.with_object([]).each_with_index { |((x, j), acc), i| acc << x + i + j }
p (1..3).each_with_object([]).with_index(-1) { |(x, acc), i| acc << x * i }

# next, break, and an empty block
r = [5, 6, 7].each_with_object([]).with_index(1) do |(x, acc), i|
  next if i == 2
  acc << x
end
p r
r = [5, 6, 7].each_with_object([]).with_index { |(x, acc), i| break acc.size if i == 2; acc << x }
p r
r = [1, 0].each_with_object([]).with_index(1) do |(x, acc), i|
  acc << i / x
rescue ZeroDivisionError
  acc << [:zero, i]
ensure
  acc << x
end
p r
r = [1, 0].each_with_object([]).with_index do |pair, i|
  pair[1] << i / pair[0]
rescue ZeroDivisionError => e
  pair.last << e.class
end
p r
p [1].each_with_object("m").with_index(3) { |(x, m), i| }

# the block's parameters are its own, and the memo is the object given
x = :x
i = :i
memo = {}
p [1, 2].each_with_object(memo).with_index(10) { |(x, m), i| i += x; m[x] = i }.equal?(memo)
p memo, x, i
add = [1, 2].map { |n| [3, 4].each_with_object([]).with_index(1) { |(y, m), j| m << -> { y * j + n } }.map(&:call) }
p add

# an Enumerable of the program's
class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
    self
  end
end
p Pairs.new.each_with_object([]).with_index(1) { |((a, b), m), i| m << [a, b, i] }

# a memo of nothing yet: other kinds of value
p [1, "b", nil].each_with_object({}).with_index { |(e, h), n| (h[e.class] ||= []) << [e, n] }

# an empty block answers nil to the each that yields
class Walk
  include Enumerable
  attr_reader :got
  def each
    @got = [(yield 1), (yield 2)]
    self
  end
end
w = Walk.new
p w.each_with_object([]).with_index(4) { |(x, m), i| }, w.got
p w.each_with_object([]).with_index { |pair, i| }, w.got
