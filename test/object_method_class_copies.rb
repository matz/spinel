# A top-level def that uses an ivar, called from classes, modules and their class sides: each runs a copy of its own
LIMIT = 3
module Tool
  def self.fmt(x) = "<#{x}>"
end
def store = @store ||= []
def note(x)
  store << x
  store.shift if store.size > LIMIT
  Tool.fmt(store.size)
end
def who = [self.class, @tag ||= to_s[0, 3]]
def level = @level || defaults
def defaults = @defaults ||= 7
def chain
  @hits = (@hits || 0) + 1
  helper(@hits)
end
def helper(n) = [n, @hits, self.class.name]
class A
  def add(x) = note(x)
  def all = store
  def w = who
  def l = level
  def c = chain
  def defaults2 = defaults
end
class B < A
  def add(x) = [super, note(-x)]
  def initialize = @level = 9
end
module M
  def mm = chain
end
class C
  include M
  class In
    def z = chain
  end
  def z = chain
end
a, b, c = A.new, B.new, C.new
4.times { |i| p note(i), a.add(i * 10), b.add(i * 100) }
p store, a.all, b.all
p who, a.w[0], b.w[0]
p level, a.l, b.l, a.defaults2
p chain, a.c, b.c, c.mm, c.z, C::In.new.z, c.mm, chain
p A.instance_methods(false).sort, A.private_instance_methods(false), a.methods(false), a.respond_to?(:note), a.respond_to?(:note, true)
p a.instance_variables, b.instance_variables, @store
class D
  LIMIT = 1
  def go = note(1)
end
d = D.new
p d.go, d.go, d.go
class E
  def go = chain
  def helper(n) = "E#{n}"
end
p E.new.go
def boom = @x.nil? ? raise("b") : 1
class F
  def go = boom
end
begin
  F.new.go
rescue => e
  p e.backtrace[0][/in .*/]
end
class F
  def two = boom
  def chain = "own"
  def run = chain
end
p F.new.run
