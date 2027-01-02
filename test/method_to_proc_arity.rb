# A Method's Proc has the Method's arity, also where a required parameter or keyword follows an optional one
def m0 = 0
def m1(a) = a
def o1(a = 1) = a
def o2(a, b = 2) = [a, b]
def r1(*r) = r
def r2(a, *r) = [a, r]
def t1(a, *r, c) = [a, r, c]
def t2(a, b = 2, c) = [a, b, c]
def t3(a, b = 2, *r, c) = [a, b, r, c]
def k1(a, k:) = [a, k]
def k2(a, k: 1) = [a, k]
def k3(a, b = 1, k:) = [a, b, k]
p method(:m0).arity, method(:m0).to_proc.arity
p method(:m1).arity, method(:m1).to_proc.arity
p method(:o1).arity, method(:o1).to_proc.arity
p method(:o2).arity, method(:o2).to_proc.arity
p method(:r1).arity, method(:r1).to_proc.arity
p method(:r2).arity, method(:r2).to_proc.arity
p method(:t1).arity, method(:t1).to_proc.arity
p method(:t2).arity, method(:t2).to_proc.arity
p method(:t3).arity, method(:t3).to_proc.arity
p method(:k1).arity, method(:k1).to_proc.arity
p method(:k2).arity, method(:k2).to_proc.arity
p method(:k3).arity, method(:k3).to_proc.arity
class C
  def initialize(n) = @n = n
  def m(a, b = 2, *r, c) = [@n, a, b, r, c]
  define_method(:d) { |a, b = 2, c| [@n, a, b, c] }
  def self.s(a, b = 1, k:) = [a, b, k]
  attr_accessor :n
  def each_one(&b) = [1, 2].map(&b)
end
c = C.new(0)
pr = c.method(:m).to_proc
p pr.arity, pr.parameters, pr.curry[1][9], pr.curry(3)[1][5][9], pr.curry(4)[1][5][6][9]
p c.method(:d).to_proc.arity, c.method(:d).arity
p C.method(:s).to_proc.arity, C.method(:s).to_proc.call(1, k: 3)
p c.method(:n).to_proc.arity, c.method(:n=).to_proc.arity
p c.method(:each_one).to_proc.arity
p C.instance_method(:m).bind(c).to_proc.arity
p [1, 2].method(:push).to_proc.arity, "a".method(:sub).to_proc.arity
begin
  pr.curry(1)
rescue ArgumentError => e
  puts e.message
end
m = [c.method(:m), C.method(:s)].map(&:to_proc)
p m.map(&:arity)
