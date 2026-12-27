module Each2
  include Enumerable
  def each; yield 1; yield 2; end
end
class A; include Each2; end
class B
  include Enumerable
  def initialize(n) = @n = n
  def each
    i = 0
    while i < @n
      yield i
      i += 1
    end
  end
end
class C < B; end
class D < B
  def to_a = [:own]
end
class E1
  include Enumerable
  def each; yield 1, 2; yield 3; end
end
class F1
  include Enumerable
  def each(&b) = [5, 6].each(&b)
end
class N; include Enumerable; end
p [*A.new], [*B.new(3)], [*C.new(2)], [*D.new(2)], [*E1.new], [*F1.new], [*B.new(0)]
a, *b = *C.new(4)
p a, b
def f(x, y = 9, *r) = [x, y, r]
p f(*B.new(4)), f(*F1.new), f(*B.new(1))
x = *F1.new
p x
begin; p [*N.new]; rescue NoMethodError => e; puts e.message.sub(/0x\h+/, ""); end
def h; yield(*F1.new); end
h { |q, r| p [q, r] }
b2 = B.new(2)
p [*b2]
p [1].push(*B.new(2)), [3, 4].values_at(*B.new(2))
class G
  include Enumerable
  def each; yield 1; end
  def all = [*self]
end
p G.new.all
class P
  def each; yield 1; yield 2; end
end
P.include(Enumerable)
p [*P.new]
class Q
  def each; yield 8; end
end
q = Q.new
p [*q].size
class Q; include Enumerable; end
p [*q]
