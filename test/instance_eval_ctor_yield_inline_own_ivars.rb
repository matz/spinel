# A constructor whose initialize yields, called in an instance_eval block:
# the initialize body's ivars are the new object's, at its class's types,
# and the block it yields to is the caller's, whose ivars are the receiver's.
class Pool
  def initialize(size)
    @size = size
    @free = []
    i = 0
    while i < size
      @free.push(yield)
      i += 1
    end
    @done = true
  end
  def size = @size
  def free = @free
  def relabel = (@size = "many")
end

class Proxy
  def initialize = (@size = 3; @made = 0)
  def made = @made
end

proxy = Proxy.new
pool = proxy.instance_eval { Pool.new(@size) { @made += 1; @made * 10 } }
p pool.size
p pool.free
p proxy.made
pool.relabel
p pool.size
p pool.instance_variables
p proxy.instance_variables
