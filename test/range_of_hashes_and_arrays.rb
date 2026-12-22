class Hash
  include Comparable
  def <=>(o) = o.is_a?(Hash) ? size <=> o.size : nil
end
def t
  r = yield
  p r
rescue => e
  puts "#{e.class}: #{e.message}"
end
a = {x: 1, y: 2, z: 3}
lo = {a: 1}
hi = {a: 1, b: 2}
t { a.clamp(lo..hi) }
t { {q: 1}.clamp(lo..hi) }
t { {}.clamp(lo..hi) }
r = lo..hi
t { r }
t { [r.begin, r.end, r.exclude_end?] }
t { a.clamp(r) }
t { a.clamp(lo..) }
t { {}.clamp(..hi) }
t { a.clamp(lo...hi) }
t { r.cover?({k: 1}) }
t { r.cover?(a) }
t { r === {k: 1, j: 2} }
t { r.include?({k: 1}) }
t { hi..lo }
t { lo..1 }
xs = [a, 1]
t { xs[0].clamp(lo..hi) }
t { a.clamp(lo, hi) }
t { a.between?(lo, hi) }
x = [1]
y = [2]
t { x..y }
t { (x..y).cover?([1, 5]) }
t { (x...y).cover?([2]) }
t { (x..y).include?([1, 5]) }
t { (x..y).to_a }
t { [1]..["a"] }
