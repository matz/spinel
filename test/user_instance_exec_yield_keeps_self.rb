class Svc
  def instance_exec(v) = yield(v)
end
def fwd(o, v) = o.instance_exec(v) { |a| [a, self.class] }
p fwd(Svc.new, 1)
class Box
  def initialize = @k = :box
  def instance_eval = yield
end
@k = :main
p Box.new.instance_eval { @k }
p Object.new.instance_exec(2) { |a| [a, self.class] }
