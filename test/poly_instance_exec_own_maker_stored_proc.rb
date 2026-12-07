# A split call's block in a program that also runs a stored Proc through
# instance_exec: a receiverless call in the block is the method's class's,
# not a top-level def of the name.

class Caller
  def title = :caller_obj
  def instance_exec(&b) = b.call
end
class Plain
  def title = :plain
end
class Keep
  def initialize(b) = @b = b
  def go(o) = o.instance_exec(&@b)
end
class Maker
  def title = :maker
  def run(o) = o.instance_exec { title }
end
def title = :top
m = Maker.new
[Caller.new, Plain.new].each { |o| p m.run(o) }
p Keep.new(proc { 7 }).go(Plain.new)
