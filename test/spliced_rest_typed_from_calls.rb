# A yielding method's *rest, which each call splices and packs at the site,
# takes the element type every call passes, so the arms a splat of it into a
# builtin makes hand the builtin typed arguments.

def up(t, *a, &b) = t.upto(*a, &b)
up("a", "c") { |s| puts s }
p up("x", "z").to_a
up("aa", "ac") { |s| print s, " " }
puts

def ctr(t, *a, &b) = t.center(*a, &b)
p ctr("ab", 6)
p ctr("ab", 7)

def fl(t, *a, &b) = t.round(*a, &b)
p fl(3.14159, 2)

def each_one(*xs)
  xs.size.times { |i| yield xs[i] }
  xs.length
end
p(each_one(1.5, 2.5) { |v| p v * 2 })
p(each_one("p", "q") { |v| p v.upcase })
p(each_one { |v| p v })

# a call with another type keeps the rest boxed
def mixed(t, *a, &b) = t.center(*a, &b)
p mixed("ab", 5)
p mixed("ab", 5, "*")
