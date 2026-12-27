# A method of Object, Kernel or a module mixed into Object does not answer for
# a Proc where Proc has its own of the name: Proc stands ahead of Object.
module Extra
  def curry = "Extra"
end
class Object
  include Extra
  def call(*a) = "Object call"
  def [](*a) = "Object []"
  def arity = "Object arity"
  def only_object = "Object only"
end
module Kernel
  def lambda? = "Kernel"
end

def run(q)
  p q.call(1)
  p q[2]
  p q.arity
  p q.lambda?
  p q.curry.class
  p q.only_object
end
run(proc { |x| [x] })

pr = proc { |x, y| [x, y] }
p pr.call(1, 2), pr[3, 4], pr.arity, pr.lambda?, pr.only_object
a = [5, 6]
p pr.call(*a)

c = pr.curry
p c.call(7).call(8), c.lambda?, c.only_object

# every other object still gets Object's
o = Object.new
p o.call(1), o[2], o.arity, o.lambda?, o.curry
