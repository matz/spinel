# A block handed on as `&b` to a class's own instance_exec runs on its
# maker's self when the method calls it, and on the receiver otherwise.

class Svc
  def val = :svc
  def instance_exec(*a, &b) = b.call(*a)
end
class Other
  def val = :other
end
class Host
  def val = :host
  def run(x, v)
    b = proc { |a| s = self; [a, s.val] }
    x.instance_exec(v, &b)
  end
end
h = Host.new
[Svc.new, Other.new].each_with_index { |o, i| p h.run(o, i) }
