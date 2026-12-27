# push, unshift and insert on a built Array, with a splat that may bring another kind
ints = [1, 2]
strs = %w[s t]
floats = [1.5]
syms = [:a]
none = []
p (1..2).to_a.push("a", *ints)
p (1..2).to_a.push(*strs)
p (1..2).to_a.push(*ints, "a")
p (1..2).to_a.push(*floats)
p (1..2).to_a.append(:q, *syms)
p (1..2).to_a.unshift("a", *ints)
p (1..2).to_a.unshift(*strs)
p (1..2).to_a.prepend(*floats, "z")
p (1..2).to_a.insert(1, "a", *ints)
p (1..2).to_a.insert(-1, *syms, *strs)
p (1..2).to_a.insert(-2, "b", *floats)
p (1..2).to_a << "a" << ints
p %w[x y].map { |s| s }.push(1, *floats)
p [1.5].map { |f| f }.unshift(*none, :s)
p %w[a b].map(&:to_sym).push(*ints)
p (1..2).to_a.push(*5, *nil, *(7..8))

# a splat of the receiver's own kind
p (1..2).to_a.push(*ints), (1..2).to_a.unshift(*ints), %w[x].map { |s| s }.push(*strs)

# as statements, with the arguments run in order
def v(x) = (puts("v #{x}"); x)
(1..2).to_a.push(v("a"), *v(ints), v(:z))
(1..2).to_a.unshift(*v(strs))
(1..2).to_a.insert(v(1), *v(strs))

def frozen
  yield
rescue FrozenError => e
  p e.class
end
frozen { (1..2).to_a.freeze.push("a", *ints) }
frozen { (1..2).to_a.freeze.unshift(*strs) }
frozen { (1..2).to_a.freeze.insert(1, *none, "a") }
