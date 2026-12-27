# inject and reduce of a reopened Enumerable are passed their arguments and
# their block as written.
module Enumerable
  def inject(*a, &b) = [:mine, a, b ? b.call(3, 4) : :none]
  def reduce(*a) = [:mine, a, block_given? ? yield(3, 4) : :none]
  def count(*a) = [:count, a]
end

class Integer
  def join2(o) = self * 10 + o
end
class Bag
  include Enumerable
  def each = yield(1)
end

pr = proc { |a, b| [a, b] }
none = nil
sym = ARGV.empty? ? :join2 : :+

p [1, 2].inject, {a: 1}.inject(1), (1..2).inject(1, 2)
p [1, 2].inject(:+), {a: 1}.inject(1, :+), ("a".."c").inject(:+)
p [1, 2].inject(:join2), {a: 1}.inject(1, :join2), ("a".."c").inject(:join2), Bag.new.inject(1, :join2)
p [1, 2].inject("+"), (1.0..2.0).inject(1, "join2")
p [1, 2].inject(&:+), {a: 1}.inject(1, &:+), Bag.new.inject(&:join2)
p([1, 2].inject { |a, b| a - b }, (1..2).inject(5) { |a, b| a - b })
p [1, 2].inject(&pr), {a: 1}.inject(1, &pr), [1, 2].inject(&none)
p [1, 2].inject(sym), {a: 1}.inject(1, sym)
p [[1, 2], 5][0].inject(1, :join2)
p [1, 2].reduce(:join2), {a: 1}.reduce(&:+), [1, 2].reduce(1, "+"), {a: 1}.reduce(2, &pr)

# Range's own count, and the forms it passes on
p (1..3).count, (1..3).count(1), (1.0..2.0).count, (1.0..).count
