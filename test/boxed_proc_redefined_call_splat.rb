# A splat into `call` on a boxed value runs the program's own Proc#call, as a
# call with its arguments written out does.
class Proc
  def call(*a, &b) = [:own, a, b ? b.call : nil]
end
class Other
  def call(*a) = [:other, a]
end
def go(v, args) = v.call(*args)
def lead(v, args) = v.call(0, *args)
p go(proc { |x| x }, [1, 2])
p go(lambda { |x, y| x }, [3, 4])
p go(proc { |x| x }.curry, [])
p go(Other.new, [5])
p lead(proc { |x| x }, [6])
v = [proc { |x| x }, 1][0]
p v.call(*[7]) { :blk }
