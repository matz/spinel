# reverse_each steps from the length the block leaves, as CRuby's does: a
# block that shrinks the Array goes on below its new end.
a = [0, 1, 2, 3, 4, 5]
r = []
a.reverse_each do |x|
  r << x
  a.pop
  a.pop
end
p r, a
s = %w[a b c d e]
t = []
s.reverse_each { |x| t << x; s.clear if x == "d" }
p t, s
f = [1.5, 2.5, 3.5]
g = []
f.reverse_each { |x| g << x; f.shift }
p g
m = [1, "two", :three, 4.0]
n = []
m.reverse_each { |x| n << x; m.pop(2) }
p n
x = [1, 2, 3]
y = []
x.reverse_each { |v| y << v; x << 9 if y.size == 1 }
p y
