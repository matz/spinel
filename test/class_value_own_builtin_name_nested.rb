# A class's own `map` and `select` on run-time values, in each other's blocks,
# three and four deep: each level is the class or an Array on its own, and the
# blocks' variables, jumps and closures are those of the block as written.
# (matz/spinel#20303)
class K
  def self.map
    r = []
    begin
      r << yield(1)
      r << yield(2)
    ensure
      $log << :left
    end
    r
  end
  def self.select = [1, 2].select { |x| yield x }
end
$log = []

def three(a, b, c) = a.map { |x| b.map { |y| c.select { |z| z.to_s != x.to_s && y } } }
def four(a, b, c, d)
  n = 0
  r = a.map { |x| b.map { |y| c.map { |z| d.map { |w| n += w.to_s.size; [x, y, z, w].join } } } }
  [n, r]
end
p three([5], K, K), three(K, [7], K), three(K, K, [1, 5]), three(["a"], ["b"], ["a", "c"])
p four(K, K, K, K), four(["a"], ["b"], ["c"], ["d"])
p four(K, ["a"], K, [3.5]), four([:s], K, [nil], K)

# elements of other types on the two sides, with variables of the block's own
def lengths(t, u)
  seen = nil
  t.map do |x|
    size = x.is_a?(Array) ? x.size : x
    u.map { |y| pair = [size, y]; seen = pair; pair.size + size }
  end + [seen]
end
p lengths(K, K), lengths([[1, 2, 3], []], K), lengths(K, ["s", :t])

# break, next, return, an exception and closures
def leave(t, u) = t.map { |x| u.map { |y| break [:b, x, y] if y == 2; y } }
def skip(t, u) = t.map { |x| next :n if x == 1; u.map { |y| next -y if y == 2; y } }
def back(t, u)
  t.map { |x| u.map { |y| return [:r, x, y] if y == 2 } }
  :never
end
def fail(t, u)
  t.map { |x| u.map { |y| raise "at #{x}, #{y}" if y == 2 } }
rescue => e
  e.message
end
def keep(t, u) = t.map { |x| u.map { |y| -> { [x, y] } } }.flatten.map(&:call)
[[K, K], [K, [1, 2]], [[1, 2], K], [[1, 2], [1, 2]]].each do |t, u|
  p leave(t, u), skip(t, u), back(t, u), fail(t, u), keep(t, u)
end
p $log.size

# a method called again from its own block
def down(t, n) = n == 0 ? [] : t.map { |x| t.map { |y| [x, y, down(t, n - 1).size] } }
p down(K, 2), down([3], 2)
