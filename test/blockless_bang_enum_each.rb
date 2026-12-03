# A blockless map!, collect!, select!, filter!, reject!, keep_if,
# delete_if or sort_by! (an Array's, or the selecting ones a Hash's), and a
# Hash's transform_values or transform_keys, answer an Enumerator holding
# the receiver: each with a block runs the method on it, typed, held in a
# local, answered by a method, or held in a boxed slot.
a = [1, 2, 3]
e = a.map!
p e
p e.size
p e.each { |x| x * 10 }
p a
s = [1, 2, 3]
p s.collect!.each { |x| x.to_s }
p s
b = [1, 2, 3, 4]
p b.select!.each { |x| x.even? }
p b.select!.each { |x| x.even? }
p b.filter!.each { |x| x > 2 }
c = [1, 2, 3, 4]
p c.reject!.each { |x| x.even? }
p c.reject!.each { |x| x.even? }
d = [1, 2, 3, 4]
p d.keep_if.each { |x| x > 2 }
f = [1, 2, 3, 4]
p f.delete_if.each { |x| x > 2 }
g = [3, 1, 2]
k = g.sort_by!
p k.each { |x| -x }
p g
h = {a: 1, b: 2}
p h.transform_values.each { |v| v * 10 }
t = h.transform_keys
p t
p t.each { |key| key.to_s }
p h.select!.each { |key, v| v > 1 }
p h
p h.select!.each { |key, v| v > 1 }
i = {a: 1, b: 2, c: 3}
p i.delete_if.each { |key, v| v > 2 }
p i.reject!.each { |key, v| v > 1 }
p i.keep_if.each { |key, v| false }
# answered by a method
def doubler(arr) = arr.map!
q = [4, 5]
p doubler(q).each { |x| x * 2 }
p q
# held in a boxed slot
z = [7, 8, 9]
m = z.map!
m = :sym if ARGV.size > 99
p m.each { |x| x - 1 }
p z
y = {x: 1, y: 2}
n = y.delete_if
n = :sym if ARGV.size > 99
p n.each { |key, v| v == 1 }
# break out of the block, and a frozen receiver
w = [1, 2, 3]
p w.map!.each { |x| break :stop if x == 2; x * 100 }
p w
fz = [1, 2].freeze
begin
  fz.map!.each { |x| x }
rescue FrozenError => ex
  p ex.class
end
