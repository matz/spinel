# K.instance_method(name) by a name the run gives.
def y(v) = yield(v)
plus = Integer.instance_method(y(:+) { |v| v })
p plus.bind_call(3, 4)
class A
  def m(x) = [self.class, x]
  def w = :w
  attr_accessor :z
  private def pv = 1
end
class B < A; def m(x) = 5; end
module Mo; def q = :q; end
class A; include Mo; end
%i[m w q z pv].each do |n|
  u = A.instance_method(n)
  p u.name, u.arity, u.class
end
p A.instance_method(y(:w) { |v| v }).bind_call(B.new)
p Mo.instance_method("q".to_sym).bind_call(A.new)
p Mo.instance_method("q" + "").bind_call(A.new)
b = B.new
p A.instance_method(y(:m) { |v| v }).bind(b).call(3)
begin; A.instance_method(y(:nope) { |v| v }); rescue NameError => e; puts e.message; p e.class; end
begin; Integer.instance_method(y(:nope) { |v| v }); rescue NameError => e; puts e.message; end
begin; Mo.instance_method(y(:nope) { |v| v }); rescue NameError => e; puts e.message; end
begin; Integer.instance_method(y(3) { |v| v }); rescue TypeError => e; puts e.message; end

ns = [:upcase, :sub, :center, :+, :each_char, :start_with?]
as = [[], ["b", "x"], [7, "*"], ["c"], [], ["ab", "a"]]
ns.zip(as) { |n, a| p String.instance_method(n).bind_call("abc", *a) unless n == :each_char }
u = Array.instance_method(y(:map) { |v| v })
p u.bind_call([1, 2, 3]) { |x| x * 2 }
p Array.instance_method(y(:push) { |v| v }).bind_call([1], 2, 3)
p Hash.instance_method(y(:fetch) { |v| v }).bind_call({ a: 1 }, :a)
p Hash.instance_method(y(:fetch) { |v| v }).bind_call({ a: 1 }, :b, 5)
p Float.instance_method(y(:floor) { |v| v }).bind_call(2.5)
p Integer.instance_method(y(:divmod) { |v| v }).bind_call(7, 2)
p Symbol.instance_method(y(:to_proc) { |v| v }).name
begin; Integer.instance_method(y(:+) { |v| v }).bind_call("s", 1); rescue TypeError => e; puts e.message; end
p Integer.instance_method(y("to_s") { |v| v }).bind_call(255, 16)
p Comparable.instance_method(y(:clamp) { |v| v }).bind_call(5, 1, 3)
p Kernel.instance_method(y(:class) { |v| v }).bind_call(5)

# the initializer, and the names a class or a module does not answer
class Ini; def initialize(x) = @x = x; def x = @x; end
i = Ini.new(1)
Ini.instance_method(y("initial") { |v| v + "ize" }).bind_call(i, 9)
p i.x
class Blank < BasicObject; def q = :q; end
class Empty; end
[-> { Mo.instance_method(y("to_") { |v| v + "s" }) }, -> { Blank.instance_method(y("to_") { |v| v + "s" }) },
 -> { Empty.instance_method(y("no_") { |v| v + "such" }) }, -> { Integer.instance_method(y("no_") { |v| v + "such" }) }].each do |l|
  l.call
rescue NameError => e
  p e.class, e.message, e.receiver
end
