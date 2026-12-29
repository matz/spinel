# The same beside a method_missing, which answers `lazy` too.
class Any
  def method_missing(n, *a) = [n, a.size]
  def respond_to_missing?(n, p = false) = true
end
p Any.new.lazy.each_with_object([]).with_index.to_a
log = []
q = [3, 4].lazy.map { |v| log << v; v }.each_with_object([]).with_index
p q.class, log
x = [1, 2, 3]
p x.lazy.each_slice(2).with_index.to_a
p (1..4).lazy.each_slice(2).with_index { |s, i| p [s, i] }.first(1)
log = []
w = [3, 4].lazy.map { |v| log << v; v }
p w.class, log, w.first(1), log
