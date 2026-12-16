# `x != call` where the call answers nil, on a boxed nil, beside a program
# class's own !=: the builtin != answers for the nil, after the call runs
class X
  def !=(o) = true
end
class Holder
  attr_reader :s
  def initialize = (@s = nil)
end
def n
  puts "n ran"
  nil
end
a = nil
p(a != n)
p(a == n)
p(Holder.new.s != n)
p(X.new != n)
b = [nil, 1][1]
p(b != n)
