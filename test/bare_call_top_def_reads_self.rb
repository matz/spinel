# A top-level def of a Kernel function's name that reads self: a block run
# with main as self calls the def, and an instance_exec arm whose
# receiver's class has its own method of the name calls that method.
def loop(*a, &b) = [:top_loop, self.class, a.size, b ? 1 : 0]

class A
  def initialize = (@iv = :iv)
  def loop(*a, &b) = [:a_loop, self.class.name, a.size, b ? 1 : 0]
end

def t
  p(yield)
end

t { A.new.instance_exec(1) { |x| [self.loop { break 7 }, @iv] } }
t { self.loop { break 7 } }
