# Class flow in a block passed to instance_exec when a class defines its own
# instance_exec: a receiverless call can reach both the receiver's class and
# the maker's class.

class ResA
  def tag = :a
end
class ResB
  def tag = :b
end
class Unrelated
  def val = ResA.new
  def instance_exec(&b) = b.call
end
class Plain
  def val = ResB.new
end
class Host
  def val = ResA.new
  def run(o) = o.instance_exec { val }
  def run_plain = Plain.new.instance_exec { val }
  def run_proc(o)
    b = proc { s = self; s.val }
    o.instance_exec(&b)
  end
end
def go(x) = x.tag
h = Host.new
p go(h.run(Unrelated.new))
p go(h.run(Plain.new))
p go(h.run_plain)
p go(h.run_proc(Unrelated.new))
p go(h.run_proc(Plain.new))
