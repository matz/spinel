# A block that runs with a self of its own writes the ivars of that self,
# whatever class it is written in: here class B's instance_eval and
# instance_exec blocks write A's @f and @h, and they store a typed Array's
# index answer that is nil. So a bit operation on those ivars may meet
# nil, whose | and ^ answer true. (array_index_answer_never_nil_bit_recv:
# an ivar only ever set to an Integer is never nil.)
class A
  def initialize
    @f = 0
    @h = 0
  end

  def f = (@f | 1)
  def h = (@h ^ 1)
end

class B
  def run(a)
    a.instance_eval { @f = [1].index(2) }
    a.instance_exec(2) { |v| @h = [1].index(v) }
  end
end

a = A.new
p a.f
p a.h
B.new.run(a)
p a.f
p a.h
p [1, 2].index(2)
