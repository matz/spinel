# An Enumerable class with no each: first(0) and take(0) answer [], a count
# CRuby refuses raises ArgumentError first, zip, to_set and a counted first
# run each, chunk_while and its kin answer a generator's Enumerator, a lazy
# chain forced runs each, a blockless call's Enumerator inspects as the call,
# and a boxed receiver that is such an instance answers as a typed one does.
# A class whose method_missing answers each walks it with each_with_index.
class Bag
  include Enumerable
end
def t
  r = yield
  p r.class
rescue NoMethodError => e
  p [e.message, e.name]
rescue ArgumentError => e
  p [e.class, e.message]
end
b = Bag.new
t { b.first(0) }
t { b.take(0) }
t { b.first(2) }
t { b.take(1) }
t { b.first(-1) }
t { b.each_slice(0) }
t { b.each_cons(-2) { } }
t { b.zip([1]) }
t { b.zip([1], [2]) { } }
t { b.to_set }
t { b.chunk_while { |x, y| x == y } }
t { b.slice_when { |x, y| x != y } }
t { b.slice_before { |x| x } }
t { b.lazy.map { |x| x }.first(1) }
p b.first(0), b.take(0)
p b.map.inspect.sub(/0x\h+/, "X")
p b.each_slice(2).inspect.sub(/0x\h+/, "X")
p b.each_with_object(1).inspect.sub(/0x\h+/, "X")
p b.min_by.inspect.sub(/0x\h+/, "X")
p b.chunk_while { }.inspect.sub(/0x\h+/, "X")
x = [b, [3, 1]][ARGV.size]
t { x.sort }
t { x.select { |v| v } }
t { x.map }
t { x.first(0) }
y = [[3, 1], b][ARGV.size]
p y.sort
class MM
  include Enumerable
  def method_missing(n, *a, &b)
    if n == :each
      b.call(3); b.call(1); b.call(2)
      self
    else
      super
    end
  end
  def respond_to_missing?(n, p = false) = n == :each || super
end
m = MM.new
m.each_with_index { |v, i| p [v, i] }
p m.each_with_index { }.equal?(m)
p m.each_with_index.to_a
