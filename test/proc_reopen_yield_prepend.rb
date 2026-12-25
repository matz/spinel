# The same with a prepended `[]`, over arguments, a lambda, a block parameter,
# a boxed value and a nil receiver.
module M
  def [](*) = "prepended"
end
class Proc
  prepend M
  def call(*) = "call"
end
def via(&blk) = blk.yield(3, 4)
def none(&blk) = blk&.yield(1)
p via { |a, b| a * b }
p none
p none { |x| x + 1 }
pr = proc { |a, b| [a, b] }
p pr.yield(1, 2)
p pr.yield([5, 6])
a = [7, 8]
p pr.yield(*a)
l = lambda { |x| x }
begin; l.yield; rescue ArgumentError => e; puts e.message; end
b = [proc { |x| x * 2 }, 1][0]
p b.yield(21)
n = [nil, proc { 1 }][0]
begin; n.yield; rescue NoMethodError => e; puts e.message; end
p n&.yield
p pr[1, 2]
p pr.call(1, 2)
