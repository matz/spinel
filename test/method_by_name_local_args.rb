# A Method of a name only the run knows, held in a local, takes the arguments
# its calls pass: on a value of no known class, by one count or several, with
# a block, in a method and in a block.
class Out
  def hey(*a, &b) = [:hey, a, b&.call]
  def one(a = 1) = [:one, a]
end
class Other
  def one(a = 1) = [:other, a]
end
x = [Out.new, Other.new, 7, "text"][ARGV.size]
n = [:hey, :one, :to_s][ARGV.size]
m = x.method(n)
p m.call(2)
p m.call
p m.call(3, 4) { 5 }
p m.(6), m[7]
def go(x, n, *a)
  m = x.method(n)
  [m.call(1), m.call(*a)]
end
p go(x, :one)
p go([Other.new, Out.new][ARGV.size], "one", 8)
%i[one hey].each do |name|
  k = x.public_method(name)
  p k.call, k.call(9)
end
num = [7, x][ARGV.size].method([:to_s, :one][ARGV.size])
p num.call, num.call(2)
begin
  x.method([:one, :hey][ARGV.size]).call(1, 2)
rescue ArgumentError => e
  p e.class
end
