class Foo; end
def ma(x) = (a, b = x; [a, b])
f = Foo.new
puts ma(f)[1].inspect
class Foo
  def to_ary = [10, 20]
end
r = ma(f)
puts r.map { |v| v.class }.inspect
