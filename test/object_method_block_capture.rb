# A literal block of an object which runs Object's or Kernel's method captures the locals around it
class Object
  def zz(n, &b) = b ? b.call(n) : :nob
  def keep(&b) = (@k = b)
  def yy = yield(4)
end
module Kernel
  def kk(&b) = b.call(8)
end
module Mz; def mm(&b) = b.call(6); end
class Object; include Mz; end
class P1; end
class P2 < P1; end
x = P1.new
n = 0
s = "a"
p x.zz(2) { |v| n += v }, n
p P2.new.zz(3) { |v| n += v }, n
p x.kk { |v| n + v }, x.mm { |v| s + v.to_s }
x.keep { n += 100 }.call
p n, x.yy { |v| n += v }, n
def go(x)
  c = 0
  x.zz(1) { c += 1 }
  x.zz(1) { c += 1 }
  c
end
p go(x), go(P2.new)
r = nil
x.zz(5) { |v| r = v }
p r
a = [1, 2]
p a.map { |i| x.zz(i) { |v| v + n } }
def early(x)
  x.zz(1) { return :left }
  :no
end
p early(x)
p x.zz(1) { break :br }
class Foo
  def initialize = (@t = 0)
  def run(o) = (o.zz(9) { |v| @t += v }; @t)
end
p Foo.new.run(x)
