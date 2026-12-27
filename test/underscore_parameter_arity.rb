# A parameter the program names with two leading underscores is counted as any other.
class K0
  def hash(__x) = 1
  def eql?(o) = true
end
h = {}
begin
  h[K0.new] = 1
  p h.size
rescue ArgumentError => e
  puts e.message
end
class K1
  def hash = 1
  def eql?(__o, __p) = true
end
h = {}
begin
  h[K1.new] = 1
  h[K1.new] = 2
  p h.size
rescue ArgumentError => e
  puts e.message
end
def f(__a) = __a
begin
  p f
rescue ArgumentError => e
  puts e.message
end
begin
  p f(1, 2)
rescue ArgumentError => e
  puts e.message
end
p f(3)
class K3
  def initialize(__a, b = 2) = @a = [__a, b]
  attr_reader :a
end
[[], [1], [1, 2, 3]].each do |x|
  p K3.new(*x).a
rescue ArgumentError => e
  puts e.message
end
def g(a, __b = 5, *r) = [a, __b, r]
begin
  p g
rescue ArgumentError => e
  puts e.message
end
p g(1), g(1, 2, 3)
class A5
  def m(__x) = 1
end
class B5
  def m = 2
end
[A5.new, B5.new].each do |o|
  p o.m
rescue ArgumentError => e
  puts e.message
end
def k(__x, z: 1) = [__x, z]
begin
  p k(z: 3)
rescue ArgumentError => e
  puts e.message
end
p k(1, z: 2)
h = {z: 4}
p k(1, **h)
begin
  p k(1, q: 3)
rescue ArgumentError => e
  puts e.message
end
def y(__a) = yield(__a)
begin
  y { |x| p x }
rescue ArgumentError => e
  puts e.message
end
y(4) { |x| p x }
pr = ->(__q) { __q }
begin
  pr.call
rescue ArgumentError => e
  puts e.message
end
m = method(:y)
p m.arity, m.parameters
class K8
  def m(__x) = __x
end
class J8 < K8
  def m(__x) = super
end
begin
  p J8.new.m
rescue ArgumentError => e
  puts e.message
end
p J8.new.m(4)
begin
  p J8.new.send(:m)
rescue ArgumentError => e
  puts e.message
end
class A9
  def m(__x) = [1, __x]
end
class B9
  def m(__x, y = 2) = [2, __x, y]
end
[A9.new, B9.new].each do |o|
  p o.m(1)
  p o.m(1, 2)
rescue ArgumentError => e
  puts e.message
end
class S10
  define_method(:q) { |__v| __v }
  def self.c(__k:) = __k
end
begin
  p S10.new.q
rescue ArgumentError => e
  puts e.message
end
begin
  p S10.c
rescue ArgumentError => e
  puts e.message
end
p S10.c(__k: 2)
if ARGV.empty?
  def c(__a) = [:one, __a]
else
  def c(__a, __b) = [:two, __a, __b]
end
begin
  p c
rescue ArgumentError => e
  puts e.message
end
p c(1)
module M11
  def mm(__a) = __a
end
class I11; include M11; end
begin
  p I11.new.mm
rescue ArgumentError => e
  puts e.message
end
class E211
  include Enumerable
  def each(__z = 3) = yield(__z)
end
p E211.new.to_a, E211.new.map { |x| x + 1 }
