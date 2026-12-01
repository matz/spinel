# A boxed receiver's object_id answers a program class's own object_id for that
# class's instances (its own, a superclass's, an included module's) and the
# builtin identity for every other value, as `hash` does.
class K
  def object_id = 42
  def hash = 7
end
class L
  def object_id = 43
end
class B
  def object_id = 9
end
class D < B; end
module M
  def object_id = 11
end
class E
  include M
end
class W
  def object_id(x) = x * 2
end

def kernel_or(v, own)
  v == own ? v : :kernel
end

ks = [K.new, "s", nil, 5, :a, 1.5]
ks.each do |e|
  v = e.object_id
  puts kernel_or(v, 42).inspect
  puts kernel_or(e.hash, 7).inspect
end

o = [K.new, "s"][ARGV.size]
v = o.object_id
puts v == 42 ? v + 1 : :kernel
puts "#{o.object_id == 42}"
puts [o.object_id == 42, o.object_id == 42].inspect

[L.new, K.new, nil].each { |e| puts kernel_or(e.object_id, 43).inspect }
[D.new, :a].each { |e| puts kernel_or(e.object_id, 9).inspect }
[E.new, 1.5].each { |e| puts kernel_or(e.object_id, 11).inspect }

w = [W.new, "s"][ARGV.size]
puts w.object_id(4)

s = "x"
a = [s, K.new]
puts a[0].object_id == a[0].object_id
puts a[0].object_id == s.object_id
