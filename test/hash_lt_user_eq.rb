# spinel: share
# Hash#< must keep user-defined == and Comparable#<=> reachable for values.
# No other operator and no object key belongs in this file: a Hash literal with
# one, like any other comparison, keeps == reachable by itself and hides the bug.

class Eq
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Eq) && n % 10 == o.n % 10
end

class TruthyEq
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o)
    return false unless o.is_a?(TruthyEq)
    (n % 10 == o.n % 10) ? 42 : nil
  end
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

class HLike
  def initialize(h) = @h = h
  def to_hash = @h
end

class ClsA
  def self.==(o) = o.equal?(ClsB) || equal?(o)
end

class ClsB; end

def box(x) = [x, 0][0]

p({ 1 => Eq.new(1) } < { 1 => Eq.new(11), 2 => Eq.new(2) })
p({ 1 => Eq.new(1) } < { 1 => Eq.new(11) })
p({ 1 => Eq.new(1) } < { 1 => Eq.new(2), 2 => Eq.new(2) })
p({ a: Eq.new(3) } < { a: Eq.new(13), b: Eq.new(4) })
p({ "x" => Eq.new(5) } < { "x" => Eq.new(15), "y" => Eq.new(6) })
p({ "x" => Eq.new(5) } < { "x" => 5, "y" => 6 })

p({ 1 => TruthyEq.new(2) } < { 1 => TruthyEq.new(12), 2 => TruthyEq.new(3) })
p({ 1 => TruthyEq.new(2) } < { 1 => TruthyEq.new(3), 2 => TruthyEq.new(3) })

p({ 1 => Cmp.new(4) } < { 1 => Cmp.new(14), 2 => Cmp.new(5) })
p({ 1 => Cmp.new(4) } < { 1 => Cmp.new(5), 2 => Cmp.new(5) })
p({ 1 => Cmp.new(4) } < { 1 => "nope", 2 => Cmp.new(5) })

p(box({ 1 => Eq.new(6) }) < box({ 1 => Eq.new(16), 2 => Eq.new(7) }))
p(box({ 1 => Eq.new(6) }) < box({ 1 => Eq.new(16) }))

p({ 1 => Eq.new(7) } < HLike.new({ 1 => Eq.new(17), 2 => Eq.new(8) }))
p({ 1 => ClsA } < { 1 => ClsB, 2 => ClsB })
p({ 1 => ClsB } < { 1 => ClsA, 2 => ClsA })
