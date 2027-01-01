# spinel: gc-stress
# the Enumerators of each_index, each_key and each_value, and with_index over any on an Array or a Hash, read their
# source when they are walked, not when they are made
a = [1, 2]
i = a.each_index
p i, i.size, i.next, i.peek
a << 3
p i.next, i.next, (i.next rescue $!.class), i.size
i.rewind
p i.next, i.to_a, i.with_index(5).to_a, i.map { |x| x * 2 }, i.include?(2)
begin; loop { i.next }; i.next; rescue StopIteration => e; p e.result; end
p i.each { |x| x }.equal?(a), i.each_slice(2).to_a, i.with_object(1).to_a, i.lazy.map { |x| x + 1 }.to_a
f = ["x"].each_index
p f, f.to_a, [].each_index.to_a, [].each_index.size
h = {a: 1, "b" => 2.5}
k = h.each_key; v = h.each_value
p k, v, k.size
h[3] = nil; h.delete(:a)
p k.next, v.next, k.next
p k.to_a, v.to_a, k.size, v.size, k.with_index.to_a, v.map { |x| x }, (k + v).to_a
k.rewind; v.rewind
p k.next, k.next, (k.next rescue $!.class)
p k.each { |x| x }.equal?(h), v.each { |x| p x }.equal?(h)
s = {1 => 2}
y = s.each_value
s[1] = 9; s[4] = 5
p y.to_a, y.next, y.sum, {}.each_key.to_a, {}.each_value.size
def g(o) = [o.each_key, o.each_value]
[{a: 1}, {2 => "z"}].each { |o| q = g(o); o[o.keys[0]] = :new; p q, q.map(&:to_a) }
s.each_key.each { |x| s.delete(x) }
p s

a = [1, 2]
es = [a.reverse_each, a.each_slice(2), a.each_cons(2), a.each_with_index, a.map, a.each_index, a.select]
ws = es.map { |e| e.with_index(1) }
a << 3
ws.each { |w| p w, w.size, w.to_a }
es.each { |e| p e.with_index.to_a, e.with_index(2).map { |x, i| [i, x] }, e.each_with_index.to_a }
p a.each_index.with_index.next, a.reverse_each.with_index { |x, i| p [x, i] }
h = {a: 1}
q = [h.each_key, h.each_value, h.reverse_each, h.each_pair]
r = q.map(&:with_index)
h[:b] = 2
r.each { |w| p w.to_a, w.size, w }
q.each { |e| p e.with_index(1).to_a }
p h.each_key.with_index { |k, i| p [k, i] }
p a.each_index.with_index.with_index(3).to_a, a.each_index.with_object([]).to_a
b = [3, 1]
p b.each_index.sort_by { |i| b[i] }, b.each_index.select { |i| b[i] > 1 }, b.each_index.with_index.to_h { |x, i| [x, i] }

# the walk itself answers what each of its source does
def result(e)
  loop { e.next }
end
z = [5, 6]
[z.each_index, z.reverse_each, z.each_slice(2), z.each_cons(2), z.each_with_index].each do |e|
  w = e.with_index(1)
  p w.each { |x| x }.equal?(z), result(w), w.with_index { |x, i| x }.equal?(z), result(w.with_index)
end
held = {a: 1}
[held.each_key, held.each_value, held.each_pair].each { |e| p e.with_index.each { |x| x }.equal?(held), result(e.with_index) }
p z.each.with_index.with_index(1).to_a
