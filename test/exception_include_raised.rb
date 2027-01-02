# spinel: share
# Two exceptions that one line raised for different callers are not equal to
# each other in a container either; a copy of one is equal to it.

class Err < StandardError; end
class Own < StandardError
  def ==(o) = super
end

def raised(e) = raise(e)
a = Err.new("x")
b = Err.new("x")
begin
  raised(a)
rescue => e
end
begin
  raised(b)
rescue => f
end
p [a].include?(f), [b].include?(e), [a].include?(e), [b].include?(f), [a, b].index(f)
p [a] == [f], [f] == [a], { k: b } == { k: e }, [b, a].count(e)
p Err.new("x") == Err.new("x"), [Err.new("x")].include?(Err.new("x")), a == Err.new("x"), Err.new("x") == e

# A copy has the backtrace of its original, read or not, and so is equal to it.
def boom(k)
  raise k, "a"
rescue StandardError => e
  e
end
[Err, Own].each do |k|
  x = boom(k)
  y = boom(k)
  puts k
  p x == x.dup, x.dup == x, x == x.clone, x.dup == x.clone, x.dup.dup == x
  p x == x.exception("a"), x == x.exception("b"), x.exception("a") == x.dup, x.exception.equal?(x)
  p [x].include?(x.dup), [x.dup, 1].index(x), { k: x } == { k: x.clone }
  p x == k.new("a"), k.new("a") == x.dup, x.backtrace == x.dup.backtrace
  x.set_backtrace(["f.rb:1"])
  p x == y, x.dup == x
  y.set_backtrace(["f.rb:1"])
  p x == y, y.dup == x, x.dup == y.dup
  y.set_backtrace(nil)
  p x == y, y == k.new("a"), y.dup == k.new("a")
end
x = boom(Own)
y = boom(Own)
p x == y, y == x, x.dup == y, y == x.clone, [x].include?(y), [x.dup].include?(y), x != y
raised = begin
  raise x.freeze
rescue Own => z
  z
end
p raised == x, x == raised, raised.frozen?, raised == y
