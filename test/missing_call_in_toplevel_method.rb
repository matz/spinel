# A call in a top-level method of a name nothing defines raises NoMethodError where it runs, for the self it runs on
$log = []
def t(x) = ($log << x; x)
def args = missing_a(t(1), t(2))
def paren = missing_b()
def keyword(k) = missing_c(t(3), k: t(k))
def splat(*a, **k) = missing_d(*a, **k)
def literal = missing_e(4) { 5 }
def used = [missing_f(6), 1]
def printed = puts(missing_g(7))
def assigned
  x = missing_h(8)
  x
end
def inner = [1].map { |x| missing_i(x) }
def on_self = self.missing_j(9)
def chained = missing_k(10).foo
def yields(x) = missing_l(yield(x))
def lam = -> { missing_m(11) }.call
def evaled = Object.new.instance_eval { missing_n(12) }
def written = (self.missing_p)
def multiple
  value, set = missing_r("x")
  [value, set]
end
def cond(c) = c ? missing_o(1) : 2
def try(l)
  p [l, yield]
rescue NoMethodError => e
  puts "#{l}: #{e.message} #{e.name.inspect} #{e.args}"
end
class K
  def go = try(:instance) { args }
  def go2 = try(:instance2) { keyword(1) }
  def go3 = args
  def go4 = try(:written) { written }
  def go5 = printed
  def self.go = try(:class) { args }
end
module Mo
  def self.go = try(:module) { splat(1, k: 2) }
end
try(:args) { args }
try(:paren) { paren }
try(:keyword) { keyword(3) }
try(:splat) { splat(1, 2, k: 3) }
try(:literal) { literal }
try(:used) { used }
try(:printed) { printed }
try(:assigned) { assigned }
try(:inner) { inner }
try(:on_self) { on_self }
try(:chained) { chained }
try(:yields) { yields(1) { |x| x + 1 } }
try(:lam) { lam }
try(:evaled) { evaled }
try(:multiple) { multiple }
try(:cond) { cond(false) }
try(:cond) { cond(true) }
K.new.go
K.new.go2
try(:go3) { K.new.go3 }
K.new.go4
try(:go5) { K.new.go5 }
try(:main) { written }
K.go
Mo.go
p $log

# a method defined later, or in the class it is called from, takes the call
def go(x) = later(x)
try(:before) { go(1) }
def later(x) = x + 1
p go(1)
def call_only(x) = only(x)
class A
  def only(x) = x * 2
  def run = call_only(4)
end
p A.new.run
begin
  call_only(1)
rescue NoMethodError => e
  puts e.message
end

# never called: the program runs
def never = missing_q(1)
