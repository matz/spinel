# The method that defines a singleton method under a run-time name is
# called before the guarded alias, through another method: the guard's
# `method_defined?` may be the one that call defined, so the guard is left
# to the run and the alias is refused.
class Object
  def stubx(name)
    define_singleton_method(name) { |*| true }
  end
end
def go(k) = k.stubx(:method_defined?)
go(Hash)
class HW < Hash
  alias_method :regular_update, :update unless method_defined?(:regular_update)
  def up(other)
    regular_update(other)
    self
  end
end
h = HW.new
p h.respond_to?(:regular_update)
