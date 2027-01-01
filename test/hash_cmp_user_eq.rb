# spinel: share
# Hash comparison operators (<, <=, >, >=, <=>) with custom ==, Comparable,
# custom keys, boxed hashes, and nested <=> calling Hash#<= / Hash#<. Each operator
# here keeps == reachable for the others: what one alone keeps is in hash_le_user_eq,
# hash_lt_user_eq and hash_spaceship_user_eq.

class Eq
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Eq) && n % 10 == o.n % 10
end

class Asym
  attr_reader :tag
  def initialize(tag) = @tag = tag
  def ==(o) = o.is_a?(Asym) && @tag == :lhs
end

class NeverEq
  def ==(_o) = false
end

class Cmp
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    return nil unless o.is_a?(Cmp)
    (n % 10) <=> (o.n % 10)
  end
end

class Key
  attr_reader :k
  def initialize(k) = @k = k
  def hash = (k % 5).hash
  def eql?(o) = o.is_a?(Key) && k % 5 == o.k % 5
end

class Wrap
  include Comparable
  attr_reader :h
  def initialize(h) = @h = h
  def <=>(o)
    return nil unless o.is_a?(Wrap)
    return 0 if @h <= o.h && o.h <= @h
    return -1 if @h < o.h
    return 1 if o.h < @h
    nil
  end
end

def box(x) = [x, 0][0]

# <=, <, >=, >, <=> symmetry on values with custom ==
h1 = { 1 => Eq.new(1) }
h1b = { 1 => Eq.new(11) }
h2 = { 1 => Eq.new(21), 2 => Eq.new(2) }
p [h1 <= h1b, h1 < h1b, h1 >= h1b, h1 > h1b, h1 <=> h1b]
p [h1 <= h2, h1 < h2, h2 >= h1, h2 > h1, h1 <=> h2]
p [box(h1) <= box(h1b), box(h1) < box(h2), box(h2) >= box(h1b), box(h2) > box(h1), box(h1) <=> box(h1b)]

# Operand order: a <= b asks a[k] == b[k]; a >= b asks b[k] == a[k]
al = { 1 => Asym.new(:lhs) }
ar = { 1 => Asym.new(:rhs) }
p [al <= ar, ar <= al, ar >= al, al >= ar]
p [al < { 1 => Asym.new(:rhs), 2 => 0 }, { 1 => Asym.new(:rhs), 2 => 0 } > al]

# Identity shortcut before user == (rb_equal)
nx = NeverEq.new
p [{ 1 => nx } <= { 1 => nx }, { 1 => nx } <= { 1 => NeverEq.new }]
p [{ 1 => nx } >= { 1 => nx }, { 1 => nx } > { 1 => NeverEq.new }]

# Comparable-derived == and custom keys
c1 = { Key.new(1) => Cmp.new(3) }
c2 = { Key.new(6) => Cmp.new(13), Key.new(2) => Cmp.new(4) }
p [c1 <= c2, c1 < c2, c2 >= c1, c2 > c1]
e1 = { Key.new(1) => Eq.new(8) }
p [e1 <= { Key.new(6) => Eq.new(18) }, e1 <= { Key.new(6) => Eq.new(9) }]
p [e1 < { Key.new(6) => Eq.new(18), Key.new(2) => 0 }, e1 < { Key.new(6) => Eq.new(9), Key.new(2) => 0 }]

# Nested <=> calling Hash#<= and Hash#< (used by Comparable and Array#sort)
w1 = Wrap.new({ 1 => Eq.new(1) })
w1b = Wrap.new({ 1 => Eq.new(11) })
w2 = Wrap.new({ 1 => Eq.new(21), 2 => Eq.new(2) })
w3 = Wrap.new({ 1 => Eq.new(31), 2 => Eq.new(12), 3 => Eq.new(3) })
p [w1 <=> w1b, w1 <=> w2, w2 <=> w1, w1 == w1b, w1 < w2, w3 > w2]
p [w3, w1, w2].sort.map { |w| w.h.size }
