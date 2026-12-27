# spinel: int64
# Regression test for emit_call_operator_arms refactor:
# - Hash#default_proc= returning a Proc into a boxed (TY_POLY) context
# - unary +/- on Int, Float, Bigint, String, Poly, Nil/Bool/Symbol
# - Object/Struct/Data <=> and !, String#clear, poly relops/binops

h = {}
h["a"] = 1
p1 = proc { |_hh, k| "def:#{k}" }
arr = [1, (h.default_proc = p1)]
puts arr[1].class
puts h["missing"]

# Unary +/- across types
big = 10**30
puts(-big)
puts(+big)
s = +"hello"
puts((-s).frozen?)
puts((+s).frozen?)
x = (1 == 1) ? -5 : "x"
puts(-x)
puts(+x)
begin
  -nil
  puts "no error"
rescue NoMethodError
  puts "nil uminus ok"
end

# String#clear on mutable and frozen
m = +"abc"
puts m.clear.inspect
puts m.inspect
begin
  "frozen".clear
  puts "no error"
rescue FrozenError
  puts "frozen clear ok"
end

# Object/Struct/Data <=>
class BoxObj; end
a = BoxObj.new
b = BoxObj.new
puts (a <=> a).inspect
puts (a <=> b).inspect
puts (a <=> 42).inspect
Pt = Struct.new(:x, :y)
puts (Pt.new(1, 2) <=> Pt.new(1, 2)).inspect
puts (Pt.new(1, 2) <=> Pt.new(1, 3)).inspect

# Poly relops and binops with side-effect ordering
log = []
lhs = (log << :lhs; (1 == 1) ? 10 : "a")
rhs = (log << :rhs; (1 == 1) ? 20 : "b")
puts(lhs < rhs)
puts(lhs + rhs)
puts log.inspect
