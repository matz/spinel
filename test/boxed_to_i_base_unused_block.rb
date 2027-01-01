# to_i(base), to_s(base), inspect(base) and count(x) with a block they leave unused, literal or given by &, on a value
# whose class is not known, beside a class that has its own
class Own
  def to_i = 4
  def to_s = "own"
  def inspect = "own!"
  def count(x = 0) = x
end
V = [255, Own.new, "aab", [1, 1, 2], nil, (1.0..2.0), "12"]
def t
  p yield
rescue ArgumentError, NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
u = proc { :u }
n = nil
s = :to_s
a = [16]
V.each do |v|
  t { v.to_s(16, &u) }
  t { v.inspect(16, &u) }
  t { v.to_i(16, &u) }
  t { v.to_i(16, &n) }
  t { v.to_i(16, &s) }
  t { v.to_i(*a, &u) }
  t { v.to_i(*a) { 1 } }
end
V.each { |v| t { v.count(1, &u) } }
def fwd(v, &b) = v.to_i(8, &b)
t { fwd(V[6]) }
t { fwd(V[6]) { 3 } }
t { fwd(V[1]) { 3 } }
def calls = (puts "base"; 16)
t { V[6].to_i(calls, &u) }
t { V[1].to_i(calls, &u) }
