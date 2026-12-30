# An object's own method is listed and answered by respond_to? once its own statement has run, not once another has.
class Bag
  def first = 3
end
class Kid < Bag; end
o = Bag.new
box = [o, 5, "s", Kid.new]
def names(x) = x.singleton_methods.sort
def ask(x) = [x.respond_to?(:other), x.respond_to?(:first), x.respond_to?(:third), x.respond_to?(:to_s)]
def report(o, box)
  p o.singleton_methods.sort, o.singleton_methods(false).sort, o.methods(false).sort
  p o.respond_to?(:other), o.respond_to?(:first), o.respond_to?(:third)
  p (o.methods - Object.instance_methods).sort, (o.public_methods(false) & [:first, :other, :third]).sort
  p names(box[0]), names(box[3]), ask(box[0]), ask(box[3])
end
report(o, box)
def o.first = 1
report(o, box)
def o.other = 2
report(o, box)
report(o.dup, box)
class << o
  def third = 3
  def to_s = "own"
  private def hid = 4
end
report(o, box)
p o.respond_to?(:hid), o.respond_to?(:hid, true)
report(o.clone, box)
q = Kid.new
def q.k1 = 1
p q.singleton_methods, q.respond_to?(:k1), q.respond_to?(:k2)
def q.k2 = 2
p q.singleton_methods.sort, q.respond_to?(:k1), q.respond_to?(:k2)

# a value an instance variable holds, its methods given in either order
class Holder
  def initialize = @o = Bag.new
  def one = (def @o.first = 1)
  def two = (def @o.fourth = 2)
  def show = p([@o.first, @o.respond_to?(:fourth), @o.respond_to?(:first), @o.singleton_methods.sort])
end
h = Holder.new
h.show
h.one
h.show
h.two
h.show
h = Holder.new
h.two
h.show
h.one
h.show
