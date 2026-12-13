# Kernel's and BasicObject's methods called with no receiver in an instance
# method answer as `self.` does: __id__, yield_self (with a block and
# without), and the method lists.
class Buffer
  def inspect
    "Buffer:#{__id__}"
  end
end
b = Buffer.new
p b.inspect == "Buffer:#{b.object_id}"

class A
  def initialize = @n = 1
  def g = 5
  def f(x)
    yield_self do
      y = x + 1
      y * 2
    end
  end
  def same = yield_self { |s| s.equal?(self) }
  def enum = yield_self.class
  def id_same = __id__ == object_id
  def lists = [methods.include?(:g), public_methods.include?(:f), singleton_methods]
end
a = A.new
p a.f(3)
p a.same
p a.enum
p a.id_same
p a.lists

class B
  def methods = :own
  def yield_self = :mine
  def ask = [methods, yield_self]
end
p B.new.ask
