# A top-level def's Method bound to nil, to a class or to the self of a block run on another object.
def named = __method__
def where = [__callee__, __dir__.class, block_given?]
def me = self
def add(a) = a + 1
class K
  M = method(:me).unbind.bind(self)
  def in_def = [1].map { method(:me).unbind.bind(self).call.class }
  define_method(:in_block) { method(:me).unbind.bind(self).call.class }
end
class Own
  def add(a) = a * 10
end

p named, where
p method(:named).unbind.bind(self).call, method(:named).unbind.bind(7).call, method(:named).unbind.bind(K.new).call
p method(:where).unbind.bind(7).call

p method(:add).unbind.bind(nil).call(1), method(:me).unbind.bind(nil).call
u = method(:me).unbind
p u.bind(nil).receiver, u.bind_call(nil), u.bind(nil) == u.bind(nil)

K.new.instance_eval { p method(:add).unbind.bind(self).call(1), method(:me).unbind.bind(self).call.class }
K.new.instance_exec(5) { |x| p method(:add).unbind.bind(self).call(x) }
Own.new.instance_eval { p method(:add).call(2) }
p K.new.in_def, K.new.in_block, K::M.call

text = ->(m) { puts m.inspect[/\A[^ ]+ [^ ]+/] }
text.(K::M)
text.(u.bind(nil))
text.(u.bind(7))
text.(u.bind(true))
text.(u.bind(K.new))
text.(u.bind(self))

class Side
  def self.bound = method(:me).unbind.bind(self)
  def self.give(o) = method(:me).unbind.bind(o).call
  class << self
    attr_accessor :add
    def own = method(:where).unbind.bind(self).call
  end
end
p Side.bound.call, Side.own, Side.give(4), Side.give(nil)
text.(Side.bound)
class Below < Own
  def self.kind = method(:me).unbind.bind(self).call
end
class Lower < Below; end
p Below.kind, Lower.kind
