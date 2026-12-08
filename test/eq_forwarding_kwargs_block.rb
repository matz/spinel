# A == that takes *args, **kwargs and &block and forwards them to an
# ivar's method builds, and compares by what it forwards to.
class U
  include Enumerable

  def initialize = @members = []
  def push(x) = @members.push(x)

  def each(*args, **kwargs, &block)
    @members.each(*args, **kwargs, &block)
  end

  def ==(*args, **kwargs, &block)
    @members.==(*args, **kwargs, &block)
  end

  def pop(*args, **kwargs, &block)
    @members.pop(*args, **kwargs, &block)
  end
end

u = U.new
u.push("a")
u.push("b")
u.each { |m| puts m }
p u == ["a", "b"]
p u == ["a"]
p u.pop
p u.to_a
w = U.new
w.push("a")
p [u].include?(w)
