# A send with a block beside a method of the name: a class's own, or a builtin's,
# comes before the top-level def.
def each_two(x) = yield(x)
class A
  def each_two(x) = yield(x * 10)
end
class B; end
def go(o) = o.send(:each_two, 1) { |v| p v }
go(A.new)
A.new.send(:each_two, 2) { |v| p v }
B.new.send(:each_two, 2) { |v| p v }
def select(x) = yield(x)
p [1, 2].send(:select) { |v| v > 1 }
begin
  BasicObject.new.__send__(:each_two, 1) { |v| p v }
rescue NoMethodError => e
  puts e.message
end
def t(x) = yield(x)
class M
  def method_missing(n, *a, &b) = [:mm, n, a]
end
p M.new.send(:t, 1) { |v| v }
p M.send(:t, 1) { |v| v }
p Kernel.send(:t, 2) { |v| v }
