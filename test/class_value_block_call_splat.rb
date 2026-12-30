# A builtin's name with a block on a value that may be a class: a splat, a
# keyword or many arguments in a nested call, and what the block declares.
class K
  def self.inject(*a, **k) = [a, k, yield(1, 2)]
  def self.map = [yield(1)]
  def self.each_slice(*a) = yield(a)
end

def splat(t, a) = t.map { |x| t.inject(*a) { |m, y| x = y; m + y } }
def safe(t, a) = t&.map { |x| t&.inject(*a) { |m, y| m + y + x } }
def keys(t) = t.map { |x| t.inject(1, z: x) { |m, y| m + y } }
def many(t) = t.map { |x| t.inject(1, 2, 3, 4, 5) { |m, y| m + y + x } }
def slices(t, n) = t.map { |x| r = []; t.each_slice(*n) { |s| r << s }; r }
p splat(K, []), splat([3, 4], []), splat(K, [5])
p safe(K, []), safe([3, 4], []), safe(nil, [])
p keys(K), many(K), slices(K, [2]), slices([1, 2, 3], [2])

# numbered parameters of a lambda in the block
def numbered(t) = t.map { -> { _1 } }
def two(t) = t.map { |x| y = x.to_s; f = -> { _1 + _2 }; [y, f.call(3, 4), [5].map { |x| z = x; z + 1 }, [6].map { it }] }
p numbered(K).first.call(7), numbered([1]).first.call(7)
p two(K), two([1, "a"])

# a parameter written in the block, of another type on each side
def written(t) = t.map { |x| x = [x]; x << x.size; [x].map { |y| y = y.first; y } }
p written(K), written(["s", nil]), written([[1], 2.5])
def shadow(t) = t.map { |x; y| y = x; [8].each { |x| y = x }; -> { it }.call(y) }
p shadow(K), shadow([1.5])
