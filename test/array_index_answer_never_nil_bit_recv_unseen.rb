# A block handed to instance_exec by `&pr` is not written out at the call,
# so the never-nil proof cannot tell whose ivars it writes: here it writes
# A's @f from class B with a typed Array's index answer that is nil, and
# @f | 1 answers true. (array_index_answer_never_nil_bit_recv_rebind: a
# block written out at the call.)
class A
  def initialize = (@f = 0)
  def f = (@f | 1)
end

class B
  def run(a)
    pr = proc { @f = [1].index(2) }
    a.instance_exec(&pr)
  end
end

a = A.new
p a.f
B.new.run(a)
p a.f
p [1, 2].index(2)
