# A Data or keyword Struct subclass's super with a keyword that names no
# member, literal or through **h: CRuby's ArgumentError.
Point = Data.define(:x, :y)

class Child < Point
  def initialize(x:, y: 1, **rest)
    super(x:, y:, **rest)
  end
end

class Explicit < Point
  def initialize(x:, y: 1)
    super(x: x, y: y, z: 9)
  end
end

Pair = Struct.new(:x, :y, keyword_init: true)

class PairChild < Pair
  def initialize(**kw)
    super(**kw)
  end
end

def try(label)
  r = yield
  p [label, :accepted, r.to_h]
rescue ArgumentError => e
  p [label, :argument_error, e.message]
end

try(:direct)     { Point.new(x: 1, y: 2, z: 3) }
try(:child)      { Child.new(x: 1, z: 3) }
try(:explicit)   { Explicit.new(x: 1) }
try(:pair_child) { PairChild.new(x: 1, z: 3) }
try(:child_ok)      { Child.new(x: 1) }
try(:pair_child_ok) { PairChild.new(x: 1, y: 2) }
try(:explicit_kw)   { PairChild.new(y: 5) }
