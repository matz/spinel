s = {"z" => 7, "a" => "two", "b" => 7}
y = {z: 7, a: "two", b: 7}
s[+"a"] = "second"
p s.values
p y.values
p s.value?("second")
p y.value?("two")
p s.value?(0)
p y.value?(0)
p s.key(7)
p y.key(7)
s.delete("a")
y.delete(:a)
p s.values
p y.values

# Grow the tables, then leave only the original pair of keys.
100.times do |i|
  s[i.to_s] = i
  y[i.to_s.to_sym] = i
end
100.times do |i|
  s.delete(i.to_s)
  y.delete(i.to_s.to_sym)
end
p s.values
p y.values
p s.value?(7)
p y.value?(7)
p s.value?(99)
p y.value?(99)
p s.key(7)
p y.key(7)

t = {"b" => "old", "c" => 3}
u = {b: "old", c: 3}
p({**s})
t.update(s)
u.update(y)
p t
p u
t.replace(s)
u.replace(y)
p t
p u
p s == t
p y == u
t["b"] = 8
u[:b] = 8
p s == t
p y == u

s.clear
y.clear
p s.values
p y.values
p s.value?(7)
p y.value?(7)
p s.key(7)
p y.key(7)
t.replace(s)
u.replace(y)
p t
p u
