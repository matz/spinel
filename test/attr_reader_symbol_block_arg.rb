# An attribute reader whose value is a Symbol, passed as a block: the
# Symbol becomes the Proc `&:name` makes, as for a def reader.
class Box
  attr_accessor :h
end
def keep(&b) = b
box = Box.new
box.h = :succ
f = keep(&box.h)
p f.call(1)
box.h = "upcase".to_sym
p keep(&box.h).call("ab")
box.h = ->(x) { x * 3 }
p keep(&box.h).call(4)
class Cfg
  attr_reader :op
  def initialize(op) = @op = op
end
p [1, 2, 3].map(&Cfg.new(:pred).op)
p [4, 5].sum(&Cfg.new(:abs2).op)
box.h = nil
p keep(&box.h)
