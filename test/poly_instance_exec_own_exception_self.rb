# instance_exec with a Proc on an exception object, in a program that also
# splits a boxed call by class.

class Svc
  def instance_exec(v) = yield(v)
end
class Plain
  def tag = :plain
end
class AppError < StandardError
  def tag = :app
  def call_it(p) = self.instance_exec(1, &p)
end
class ChildError < AppError
  def tag = :child
end
def fwd(o, v) = o.instance_exec(v) { |a| [a, self.class] }
p fwd(Svc.new, 1)
p fwd(Plain.new, 2)
p AppError.new("a").call_it(->(v) { [v, tag] })
p ChildError.new("c").call_it(->(v) { [v, tag] })
