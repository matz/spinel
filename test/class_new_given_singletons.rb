# a class made by Class.new, in a local, given class methods right after it
class Base
  def self.kind = :base
  def self.show = [kind, name.class]
end
a = Class.new(Base)
def a.kind = :a
p a.kind, a.show
b = Class.new(Base)
b.define_singleton_method(:kind) { :b }
b.define_singleton_method(:more) { |x, y = 2, *r, k: 3| [x, y, r, k, kind] }
p b.show, b.more(1), b.more(1, 5, 6, k: 7)
c = Class.new(Base)
class << c
  def kind = [:c, super]
end
p c.show
d = Class.new(Base)
d.instance_eval do
  def kind = :d
  define_singleton_method(:other) { [kind] }
end
p d.show, d.other
e = Class.new(Base)
e.class_eval do
  def self.kind = :e
  def inst = 5
end
p e.show, e.new.inst
f = Class.new(Base)
f.instance_eval { define_singleton_method(:kind) { :f } }
p f.show
g = Class.new(Base) { def self.kind = :first }
def g.kind = :second
p g.show
h = Class.new(Base)
i = Class.new(Base)
def h.kind = :h
def i.kind = :i
p h.show, i.show
j = Class.new(StandardError)
def j.kind = :j
begin
  raise j, "m"
rescue => err
  p err.class.kind, err.message
end
l = Class.new(Base)
p l.kind
K = Class.new(Base)
K.instance_eval { define_singleton_method(:kind) { :const } }
p K.show
def made
  m = Class.new(Base)
  def m.kind = :made
  m
end
p made.show
def last
  n = Class.new(Base)
  def n.kind = :last
end
p last, Base.show
2.times do
  o = Class.new(Base)
  def o.kind = super.to_s
  p o.show
end
