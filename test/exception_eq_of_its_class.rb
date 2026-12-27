# == and != of a rescued exception call the == its class defines, whatever
# the rescue's type; any other exception keeps Exception#==.
class My < StandardError
  def ==(o) = o == 1
end
def get(k)
  raise k, "a"
rescue => x
  x
end
a, b = [1, 2].map { get(RuntimeError) }
m = get(My)
p m == 1, m == 2, m != 1, m != 2, m == m
p m.eql?(m), m.equal?(m)
p a == b, a != b, a == a, a == m, m == a, a == 1
p [a].include?(b), [m].include?(1), [1, m].index(1), [a, m].map { |v| v == 1 }
x = nil
x = a if ARGV.size > 5
p x == nil, x == a, a == nil, m == nil
