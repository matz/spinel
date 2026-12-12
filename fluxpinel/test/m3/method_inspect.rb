# Method#inspect and UnboundMethod#inspect: the owner, the parameters and
# the place of a method of the program, as p, to_s and inspect print them.

module M
  def mm(a); end
end

class A
  def i(x, y = 1); end
  def r(*a, k:, o: 2, **kw, &b); end
  def u(_, _x); end
  def self.s(q); end
  def n; end
  def kr(a, b = 2, *c, d, e:, f: 3, **g, &h); end
  def nk(**nil); end
  def fw(...); end
  def anon(*, **, &); end
  def star(*); end
  alias_method :al, :n
end

class B < A; end
class C; include M; end

def show(m)
  puts m.inspect.gsub(/\S*\/(\w+\.rb):/, '\1:').gsub(/0x\h+/, "0xX")
end

a = A.new
def a.sing(z); end
o = Object.new
def o.x; end

show A.instance_method(:i)
show a.method(:i)
show a.method(:r)
show a.method(:u)
show A.method(:s)
show a.method(:n)
show a.method(:kr)
show a.method(:nk)
show a.method(:fw)
show a.method(:anon)
show a.method(:star)
show a.method(:al)
show B.new.method(:i)
show B.instance_method(:i)
show C.new.method(:mm)
show C.instance_method(:mm)
show B.method(:s)
show a.method(:sing)
show o.method(:x)
show a.method(:i).unbind
show "s".method(:upcase)
show [].method(:push)

m = a.method(:i)
puts m.to_s.sub(/\S*\/(\w+\.rb):/, '\1:')
puts "#{m}".sub(/\S*\/(\w+\.rb):/, '\1:')
puts [m].inspect.sub(/\S*\/(\w+\.rb):/, '\1:')

class Boom; def inspect = raise("no"); end
b = Boom.new
def b.s = 1
p b.method(:s).call
p b.method(:s).owner.to_s.sub(/0x\h+/, "0xX")

class Loud
  def initialize = (@n = 0)
  def inspect = "#<Loud #{@n += 1}>"
end
l = Loud.new
def l.sing2 = 1
m = l.method(:sing2)
l.inspect
puts m.inspect.sub(/\S*\/(\w+\.rb):/, '\1:')
