# `const_set(:N, v)` in a class body and `M.const_set(:N, v)` are the
# constant writes they spell (desugar_const_set_write) in a program whose own
# const_set is a plain class's instance method: an options object answering
# any name through accessors of its own, which no class or module value
# reaches -- Module's const_set is what the bodies call. (A const_set a
# class or module value could reach -- one on Module, Class, Object or
# Kernel, a module's, a singleton's -- keeps the calls, as before.)
class Opts < Hash
  def const_set = self[:const_set]
  def const_set=(v); self[:const_set] = v; end
  def const_set! = self[:const_set] || raise(KeyError, ":const_set is blank")
end
o = Opts.new
o.const_set = 3
p o.const_set, o.const_set!
module Values; end
module Nodes
  class Unary
    attr_reader :x
    def initialize(x) = @x = x
  end
  const_set(:Limit, Class.new(Unary))
  const_set("Lock", 7)
end
Values.const_set(:G, 13)
p Nodes::Limit.new(1).x, Nodes::Lock, Values::G
Object.const_set(:H, 5)
p H, Opts.new.const_set
