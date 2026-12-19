# Array#unshift on an Array of mixed elements (a PolyArray, also reached
# boxed through a Hash value) keeps room at the front, as the typed arrays
# do, instead of moving every element on each call. Contents and order must
# stay CRuby's across growth, the inline buffer, shift/unshift mixes and
# insert(0, x).
h = {}
h["list"] = []
i = 0
while i < 5000
  h["list"].unshift(i.even? ? "s#{i}" : i)
  i += 1
end
l = h["list"]
p l.length, l.first(4), l.last(4), l[2500]

a = [1, "two"]
a.unshift(:x)
a.unshift(nil)
p a
a.shift
a.unshift(3.5)
a.unshift("y")
p a

b = []
20.times { |k| b.unshift(k.odd? ? k : k.to_s); b.shift if k % 3 == 0 }
p b

c = [1, "a"]
100.times { |k| c.insert(0, k) }
p c.length, c[0], c[99], c[100], c[101]
c.push("end")
p c.last, c.sum { |e| e.is_a?(Integer) ? e : 0 }
