# find, any?, all?, none? and one? on a lazy chain over a value that may be an
# Enumerator or something else stop at the item that settles them.
def src(k)
  case k
  when 0 then Enumerator.new { |y| i = 0; loop { print i, " "; y << (i += 1) } }
  when 1 then [1, 2, 3, 4]
  when 2 then (1..)
  else 5
  end
end
3.times do |k|
  e = src(k)
  p e.lazy.map { |v| v + 1 }.find { |v| v > 2 }, e.lazy.detect { |v| v == 1 }
  p e.lazy.any? { |v| v > 2 }, e.lazy.all? { |v| v < 3 }, e.lazy.none? { |v| v == 2 }
  p e.lazy.map { |v| v * 2 }.one? { |v| v < 5 }
end
begin
  src(3).lazy.find { |v| v }
rescue NoMethodError => x
  puts x.message
end

# a method that answers an Enumerator without a block, its loop's value with one
class Tree
  def initialize(v, *kids) = (@v = v; @kids = kids)
  attr_reader :v, :kids

  def upto(n)
    return enum_for(:upto, n) unless block_given?
    n.times { |i| yield i }
  end

  def pairs
    return to_enum(:pairs) unless block_given?
    yield 1, "a"
    yield 2, "b"
    3
  end
end
t = Tree.new(1)
p t.upto(5).lazy.map { |x| x + 1 }.find { |x| x > 1 }, t.upto(3).lazy.find { |x| x > 5 }
p t.upto(3).lazy.all? { |x| x < 3 }, t.upto(3).lazy.any? { |x| x > 5 }, t.upto(3).lazy.none? { |x| x > 5 }
p t.upto(3).lazy.one?(&:zero?), t.upto(3) { |x| print x }
p t.pairs.lazy.find { |_, s| s == "b" }, t.pairs.lazy.any? { |i, _| i > 2 }

# the chain held in a local
l = t.upto(4).lazy.map { |x| x * 3 }
p l.find { |x| x > 4 }, l.any?(&:even?), l.first(2)

# nil and false are items as others are
x = [src(3), [nil, false, 3].each].last
p x.lazy.find(&:nil?), x.lazy.any?(&:nil?), x.lazy.none? { |v| v == false }, x.lazy.find { |v| v == false }
