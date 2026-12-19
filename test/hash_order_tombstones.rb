# A delete leaves its place in the insertion order behind; every reader of
# the order sees only the entries, in CRuby's order, for every kind of key
# and value.
def walk(h, n)
  n.times { |i| h.delete(h.keys[i * 3 % h.size]) if h.size > 4 }
  k = h.keys.first
  v = h[k]
  h.delete(k)
  h[k] = v
  p h.keys, h.values, h.to_a.first(2), h.first, h.size
  p h, h.inspect.size, h == h.dup, h.merge({}) == h
  a = []
  h.each { |kk, vv| a << kk if vv.to_s.size.odd? }
  a.each { |kk| h.delete(kk) }
  p h.keys
  p h.shift, h.first(2), h.take(1), h.min_by { |kk, _| kk.to_s }
end

ii = {}
40.times { |i| ii[i] = i * i }
walk(ii, 9)
si = {}
40.times { |i| si["k#{i}"] = i }
walk(si, 9)
ss = {}
40.times { |i| ss["k#{i}"] = "v#{i * 7}" }
walk(ss, 9)
is = {}
40.times { |i| is[i] = "v#{i}" }
walk(is, 9)
sy = {}
%i[a b c d e f g h i j k l m n o p].each_with_index { |s, i| sy[s] = [i] }
walk(sy, 5)
sp = {}
40.times { |i| sp["k#{i}"] = i.even? ? i : "s#{i}" }
walk(sp, 9)
pp = {}
40.times { |i| pp[i.even? ? i : "k#{i}"] = i.even? ? [i] : i }
walk(pp, 9)

# every key out, from the front, from the back, and interleaved with reads
h = {}
1000.times { |i| h[i] = i }
1000.times { |i| h.delete(i); h[i + 1000] = i if i % 3 == 0 }
p h.size, h.first, h.keys.last(3)
1000.times { |i| h.delete(1999 - i) }
p h.size, h.keys.first(3), h.shift
q = {}
300.times { |i| q["k#{i}"] = i }
s = 0
while (kv = q.shift)
  s += kv[1]
  q["z#{kv[1]}"] = -1 if kv[1] % 50 == 0 && kv[1] > 0
end
p s, q

# an LRU: a hit moves to the end, a miss past capacity evicts the oldest
lru = {}
hits = 0
3000.times do |i|
  k = (i * i + i / 3) % 67
  if lru.key?(k)
    hits += 1
    lru[k] = lru.delete(k)
  else
    lru[k] = i
    lru.delete(lru.first[0]) if lru.size > 40
  end
end
p hits, lru.size, lru.first, lru.keys.last(3)

# mutation during each: the current key, a later one, an earlier one
m = {}
10.times { |i| m[i] = i }
seen = []
m.each { |k, _| seen << k; m.delete(k) if k.even?; m.delete(k + 3) if k == 1; m.delete(0) if k == 5 }
p seen, m
m.select! { |k, _| m.delete(k + 1) if k == 1; k != 7 }
p m
r = {}
20.times { |i| r["s#{i}"] = i }
r.delete_if { |k, v| r.delete("s#{v + 1}") if v == 4; v % 3 == 0 }
p r, r.keys.size
r.reject! { |_, v| v > 10 }
p r.to_a.last, r.sum { |_, v| v }, r.count, r.map { |k, _| k }.last
t = {}
30.times { |i| t[i] = i }
15.times { |i| t.delete(i * 2) }
p t.transform_values { |v| v * 2 }.first(3), t.select { |k, _| k > 20 }, t.invert.first, t.sort_by { |k, _| -k }.first
p t.min_by { |k, _| k }, t.find { |k, _| k > 10 }, t.each_with_index.first, t.group_by { |k, _| k % 3 }.keys
t.rehash
p t.first, t.keys.size, t.any? { |k, _| k == 3 }, t.key(29), t.values_at(1, 2, 3)
u = t.dup
u.update({ 1 => 0, 100 => 1 })
p u.first, u.to_a.last, u == t, t.replace(u) == u, t.keys.last
t.clear
t[5] = 5
p t, t.first

# Read the sparse order directly, before keys or iteration can compact it.
dst = {0 => [0], 1 => [1], 2 => [2], 3 => [3]}
dst.delete(1)
dst.replace({4 => [4]})
p dst.keys, dst[4]

words = {1 => "a", 2 => "b", 3 => "c", 4 => "d"}
words.delete(2)
p words.compact

other = {1 => 10, 2 => 20, 3 => 30, 4 => 40}
other.delete(2)
p({1 => 1}.merge(other) { |_, x, y| x + y })

mixed = {"gone#{1}" => 0, "a" => 1, "b" => "two", "c" => 3}
mixed.delete("gone1")
GC.start
p mixed == {"a" => 1, "b" => "two", "c" => 3}

class DeleteOnMatch
  def ==(other)
    $pairs.delete(:a)
    true
  end
end
obj = DeleteOnMatch.new
$pairs = {a: obj, b: 2}
pair = $pairs.rassoc(3)
p pair[0], pair[1].equal?(obj), $pairs.keys

selected = {a: 1, b: "two", c: 3}
p selected.select { |k, v| selected.delete(k) if k == :a; true }
p selected

source = {a: 1, b: 2}
p(source.select { |k, v| source[:c] = 3; source.delete(:b); true })
p source

walk = {a: 1, b: 2, c: 3, d: 4, e: 5}
p(walk.map do |k, v|
  if k == :c
    walk.delete(:a)
    walk.delete(:b)
  end
  k
end)
