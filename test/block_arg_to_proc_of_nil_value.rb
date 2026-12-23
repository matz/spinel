# `&obj` where obj may be nil or an object with its own #to_proc: nil is no
# block, and to_proc runs once for the object.
class Conv
  def initialize(v) = @v = v
  def to_proc = proc { @v }
end
def yield_it
  block_given? ? yield : :no_block
end
def take(&b) = b.nil? ? :none : b.call
def via_yield(o)
  yield_it(&o)
end
def via_param(o) = take(&o)
p via_yield(Conv.new(1))
p via_yield(nil)
p via_param(Conv.new(2))
p via_param(nil)

$n = 0
def maybe(x)
  $n += 1
  x ? Conv.new(x) : nil
end
p yield_it(&maybe(3))
p yield_it(&maybe(nil))
p $n

class Holder
  def initialize(c) = @c = c
  def run = yield_it(&@c)
end
p Holder.new(Conv.new(4)).run
p Holder.new(nil).run
p [1, 2].map(&Conv.new(5))
