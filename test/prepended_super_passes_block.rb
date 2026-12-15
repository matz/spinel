module HashSuper
  def fetch(k) = super(k)
  def delete(k, *rest) = super
  def map(*args) = [:hash, super]
  def select = [:hash, super]
end
module ArraySuper
  def fetch(i) = super
  def delete(v) = super(v)
  def map = [:array, super]
  def sort_by = [:array, super]
  def sum(*args) = [:array, super]
end
module StringSuper
  def each_char = super
  def sub(*args) = [:string, super]
end
class Hash; prepend HashSuper; end
class Array; prepend ArraySuper; end
class String; prepend StringSuper; end

h = {1 => 2, 3 => 4}
p h.fetch(1), h.fetch(5) { |k| k * 10 }
p h.delete(9) { |k| k + 1 }, h.delete(1), h.delete(1)
p h.map { |k, v| k + v }
p h.select { |k, v| v > 3 }

a = [10, 20, 30]
p a.fetch(1)
p a.delete(99) { |v| v + 1 }, a.delete(10), a.delete(10)
p a.map { |x| x + 1 }
p a.sort_by { |x| -x }
p a.sum { |x| x * 2 }

s = +"abc"
r = []
s.each_char { |c| r << c.upcase }
p r
p "banana".sub("an") { |m| m.upcase }
begin
  h.fetch(77)
rescue KeyError => e
  puts e.message
end
begin
  a.fetch(77)
rescue IndexError => e
  puts e.message
end
