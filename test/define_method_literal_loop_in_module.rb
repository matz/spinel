# A module's method that defines a method for each name of a literal list,
# in the classes that extend the module: each method reads its own name.
module Marks
  def marks
    %i[x y].each { |n| define_method(n) { "v=#{n}" } }
  end
  def pairs
    [:a, :b].each { |n| define_method("#{n}_pair") { |k = n| [n, k, [1].map { |i| [i, n] }, defined?(n)] } }
  end
  def counts
    [1, 2].each { |n| define_method("plus#{n}") { |v| v + n } }
  end
  def words
    %w[up down].each { |w| define_method(w) { hand(w) } }
  end
end

class One
  extend Marks
  marks
  pairs
  counts
  words
  def hand(s) = "one #{s}"
end
class Two
  extend Marks
  marks
  counts
  words
  def hand(s) = "two #{s}"
end
class Sub < Two
  pairs
end

one = One.new
two = Two.new
p one.x, one.y, two.x, two.y
p one.a_pair, one.b_pair(3), Sub.new.b_pair
p one.plus1(10), one.plus2(10), two.plus2(20)
p one.up, one.down, two.up, two.down
