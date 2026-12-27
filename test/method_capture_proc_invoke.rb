# A Proc's call, [], yield and === taken as a Method call the Proc with
# the arguments the Method is given.
class Config
  JOIN = ->(a, b) { "#{a}-#{b}" }
  attr_reader :pair
  def initialize = @pair = JOIN
end
p Config.new.pair.method(:[]).call("x", 2)

f = ->(a, b) { "#{a}-#{b}" }
p f.method(:[]).call("x", 2)
m = f.method(:call)
p m.call("y", 3)
p m.call(1.5, :z)
p f.method(:yield).call([1], nil)
g = proc { |a, b = 0| [a, b] }
p g.method(:call).call("q")
p g.method(:===).call(7, 8)
p g.method(:call).owner
w = f.method(:===)
p w.name, w.arity, w.owner

# (a block parameter's, called with a block of its own)
def inner(&callback)
end
def outer(&callback)
  callback.method(:call).call { inner { |&blk| blk.call } }
end
puts outer { "kept" }
def twice(&b) = b.method(:call).call(2) * 2
p twice { |v| v + 1 }
