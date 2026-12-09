# A split call's block whose parameter default calls a method or reads self.

class Caller
  def title = :caller_obj
  def instance_exec(&b) = b.call
end
class Plain
  def title = :plain
end
class Maker
  def title = :maker
  def run(o) = o.instance_exec { |x = title| x }
end
def title = :top
m = Maker.new
[Caller.new, Plain.new].each { |o| p m.run(o) }

class Other
  def title = :other
  def run(o) = o.instance_exec { |x = self| x.title }
end
n = Other.new
[Caller.new, Plain.new].each { |o| p n.run(o) }
