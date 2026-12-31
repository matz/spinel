# A method made of Kernel's send or public_send runs as Kernel's where the program has an `empty?` of its own for Array
# and Hash.
class Array
  def empty? = true
end
class Hash
  def empty? = true
end
class Target
  define_method(:call_it, Kernel.instance_method(:send))
  define_method(:call_public, Kernel.instance_method(:public_send))
  def key(*a, **k) = [:key, a, k]
end
t = Target.new
p t.call_it(:key), t.call_it(:key, 1, b: 2), t.call_public(:key, 3)
begin
  t.call_it
rescue ArgumentError => e
  p e.message
end
p [1].empty?, { a: 1 }.empty?
