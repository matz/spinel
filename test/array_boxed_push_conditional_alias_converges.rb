# A boxed push into a local that is one of two other locals' Arrays (`c = g ? t : h`)
# makes both the general Array, and the fixpoint settles.
def fill(v, g)
  head = Array.new(0) { 0 }
  tail = Array.new(0) { 0 }
  c = g ? tail : head
  c << v[0]
  c << v[1]
  [head, tail]
end

p fill([1, 2], true)
p fill([1.5, "x"], false)
