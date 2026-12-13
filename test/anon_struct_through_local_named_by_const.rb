# A Struct class reaching a constant through a local (`C = _ =
# Struct.new(:v)`, or `k = Struct.new(:w)` then `E = k`) takes the
# constant's name, as CRuby names any anonymous class a constant holds.
C = _ = Struct.new(:v)
p C
p C.name
p C.new(1)

k = Struct.new(:w)
p k.name
E = k
p k
p E.name
p E.new(2)

module A
  class Context
  end
end

module B
  Context = _ = Struct.new(:v)
  def self.make(x) = Context.new(x)
end

p B::Context
p B::Context.name
p B::Context.inspect
p B.make(3)
p A::Context
