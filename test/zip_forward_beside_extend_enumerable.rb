# zip and product forwarded with a splat and a block to a value known only at run time, in a program where a class extends
# Enumerable (and so has a zip)
class Own
  extend Enumerable
  def self.each = yield(7)
end
def pick(*a) = a[ARGV.size]
def fwd(t, *a, &b) = t.zip(*a, &b)
def either(t, *a, &b) = b ? t.zip(*a, &b) : t.zip(*a)
def cross(t, *a, &b) = t.product(*a, &b)
ary = pick([3, 4], 1)
p fwd(ary, [5, 6])
p fwd(ary, [5, 6], [7, 8])
p either(ary, [5, 6])
p cross(ary, [5, 6])
