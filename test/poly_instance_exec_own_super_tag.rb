# A receiverless call in a split call's block: the receiver's method where
# the class's own instance_exec passes the block on through super, the
# caller's where it yields.

class Base
  def tag = :base
end
class Svc < Base
  def tag = :svc
  def instance_exec(*a, &b) = super(*a, &b)
end
class Yielder
  def tag = :yielder
  def instance_exec(v) = yield(v)
end
class Plain
  def tag = :plain
end
class Host
  def tag = :host
  def run(o, v) = o.instance_exec(v) { |a| [a, tag] }
end
h = Host.new
[Svc.new, Yielder.new, Plain.new].each_with_index { |o, i| p h.run(o, i) }
def tag = :main
def run(o, v) = o.instance_exec(v) { |a| [a, tag] }
[Svc.new, Yielder.new, Plain.new].each_with_index { |o, i| p run(o, i) }
