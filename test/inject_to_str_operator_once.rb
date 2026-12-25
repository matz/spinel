# inject(op) on an Enumerable with no each, where op answers to_str:
# the operator is converted once, before the each is found missing.
class Seq
  include Enumerable
end
class Child < Seq
end
class Op
  def to_str
    p :converted
    "+"
  end
end
def apply(x, op)
  x.inject(op)
rescue NoMethodError => e
  p e.name
end
apply(Child.new, Op.new)
apply(Seq.new, Op.new)
