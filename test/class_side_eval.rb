# A class's own `def self.eval` calls itself, as an instance's does.
class Calc
  Node = Struct.new(:op, :l, :r)
  def self.eval(n) = n.is_a?(Node) ? eval(n.l).public_send(n.op, self.eval(n.r)) : n
  def self.both(a, b) = [eval(a), eval(b)]
  def run(n) = self.class.eval(n)
end
t = Calc::Node.new(:+, 1, Calc::Node.new(:*, 2, 3))
p Calc.eval(t), Calc.both(4, t), Calc.new.run(t)

module Steps
  module_function
  def eval(n) = n > 3 ? n : eval(n + 1)
end
p Steps.eval(0)

class Base
  class << self
    def eval(n) = n > 3 ? [name, n] : eval(n + 1)
  end
end
class Sub < Base
  def self.run = eval(1)
  def self.each_one(a) = a.map { |x| eval(x) }
end
p Base.eval(0), Sub.run, Sub.each_one([2, 9])

# beside a class whose instances have the method
class Inst
  def eval(n) = n.zero? ? :done : eval(n - 1)
  def self.start = new.eval(2)
end
p Inst.start
