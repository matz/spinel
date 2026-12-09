# A block with a nested block that reads self, under a receiverless call:
# the call is not split by class, and the block runs on the receiver, also
# for a class whose own instance_exec passes it on through super.

class Svc
  def title = yield
  def instance_exec(*a, &b) = super(*a, &b)
end
class Plain
  def title = yield
end
def title = yield
def run(o) = o.instance_exec { title { self.class } }
p run(Svc.new)
p run(Plain.new)
def pair(o) = o.instance_exec(1) { |a| title { [a, self.class] } }
p pair(Svc.new)
p pair(Plain.new)
