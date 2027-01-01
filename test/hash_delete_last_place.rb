# A delete of the entry stored last leaves no tombstone in the insertion
# order: the order, the head, a walk in progress and a suspended one all
# read as they do after any other delete.
h = { "a" => 1, "b" => 2, "c" => 3 }
h.delete("c")
h["d"] = 4
p h, h.keys, h.first
h.delete("a")
h.delete("d")
p h, h.first, h.size
h["e"] = 5
h.delete("e")
h.delete("b")
p h, h.first, h.empty?
h["z"] = 26
p h, h.first, h.shift, h

# an LRU's touch: delete and store again, many times over
lru = {}
8.times { |i| lru["k#{i}"] = i }
200.times do |i|
  k = "k#{(i * 5) % 8}"
  v = lru.delete(k) || 0
  lru[k] = v + 100
  lru.delete(lru.first[0]) if i % 7 == 0 && lru.size > 3
  lru["n#{i}"] = i if i % 11 == 0
end
p lru, lru.keys, lru.values.sum

# the last entry deleted from inside a walk, then one deleted before it
seen = []
w = { 1 => "a", 2 => "b", 3 => "c", 4 => "d" }
w.each do |k, v|
  seen << k
  w.delete(4) if k == 2
  w.delete(1) if k == 3
end
p seen, w
w[5] = "e"
p w, w.to_a.last

# every kind of key
s = { a: 1, b: 2 }
s.delete(:b); s[:c] = 3; s.delete(:c); s[:d] = 4
p s, s.keys
i = { 10 => 1, 20 => 2 }
i.delete(20); i[30] = 3; i.delete(10); i.delete(30); i[40] = 4
p i, i.first
m = { 1 => "x", "y" => 2, nil => 3 }
m.delete(nil); m[:q] = 9; m.delete(:q); m.delete(1)
p m, m.keys
t = { "p" => "q", "r" => "s" }
t.delete("r"); t["u"] = "v"; t.delete("p"); t.delete("u")
p t, t.size

# a suspended external walk sees the order as it stands
e = { "a" => 1, "b" => 2, "c" => 3 }
en = e.each
p en.next
e.delete("c")
p en.next
p e

# delete_if / reject! / shift mixed with stores
d = {}
20.times { |n| d[n] = n * n }
d.delete(19); d.delete(18); d[100] = 1; d.delete_if { |k, _| k.odd? }
d.delete(100); d[7] = 49
p d.keys, d.shift, d.keys.last
