def fwd(t, *a) = t.to_a(*a)
def pick(n) = n == 0 ? [3, 1, 2] : (1..4)
2.times { |i| p((fwd(pick(i)) rescue $!)) }
class A
  def to_a(*) = :own
end
p fwd(A.new)
