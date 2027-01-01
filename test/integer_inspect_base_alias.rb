# Integer#inspect takes a base. An alias, a method or an undef the program gives Integer under the name is the program's.
def pair = yield(5, 2)
def try = (yield rescue $!.class)
puts pair(&:inspect), 255.inspect(16)
class Integer
  def render(base = 0) = "custom #{base}"
  alias inspect render
end
n = 200
puts 15.inspect(16), n.inspect(2), [7.inspect(8)].first, pair(&:inspect)
class Integer
  undef inspect
end
p try { n.inspect(16) }, try { 15.inspect(16).size }
