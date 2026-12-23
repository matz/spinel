# the method_missing of a class made before the guard may run; another class's
# forwarding one, made after it, cannot
class Quiet
  def method_missing(n, *a) = n.to_s
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(n, *a) = @t.public_send(n, *a)
end
p Quiet.new.foo
class Tab < Hash
  alias_method :regular_update, :update unless method_defined?(:regular_update)
  def update(o) = (regular_update(o); self)
end
t = Tab.new
t.update({ b: 2 })
p t
p Fwd.new([1]).size
