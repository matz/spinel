# instance_exec / instance_eval with a block on a boxed receiver that may
# be an instance of a class defining the method itself: that class's
# method answers for its instances, the builtin for any other value.

class Svc
  def instance_exec(v) = [:own, v]
  def instance_eval = :own_eval
end

class Plain
  def tag = :plain
end

def fwd(o, v) = o.instance_exec(v) { |a| [a, self.class] }
p fwd(Svc.new, 1)
p fwd(Object.new, 2)
p fwd(Plain.new, 3)

o = [Svc.new, Plain.new].first
p o.instance_exec(4) { |a| a }
q = [Plain.new, Svc.new].first
p q.instance_exec(5) { |a| [a, tag] }

e = [Plain.new, Svc.new]
p e.map { |x| x.instance_eval { self.class } }
