# instance_exec that is an alias of a method taking the block.

class A
  def run(&b) = b.call
  alias instance_exec run
end
class B
  def tag = :b
end
def f(o) = o.instance_exec { 42 }
p f(A.new)
p f(nil)
p f(B.new)
def g(o) = o.instance_exec { self.class }
p g(A.new)
p g(B.new)

class Forward
  def val = :forward
  alias mv val
  def instance_exec(&b) = super(&b)
end
class Plain
  def val = :plain
  alias mv val
end
class Maker
  def run(o) = o.instance_exec { mv }
end
def mv = :top
m = Maker.new
p m.run(Forward.new)
p m.run(Plain.new)
