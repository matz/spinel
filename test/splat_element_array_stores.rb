# An Array that reaches a method through a splat takes a store of another kind.
def push(m) = m << "x"
def hand(*a) = push(*a)
def spread(a) = push(*a)
p push(*[[9]])
p hand([9])
p spread([[1.5]])
rows = [[9]]
p push(*rows)
p rows

# through a local the rest is copied to
def copied(*a)
  t = a
  m = t[0]
  m << "y"
  m
end
v = [9]
p copied(v)
p v

# and a walk's memo that comes from a splat
def collect(h, *a) = h.each_with_object(*a) { |x, m| m << x }
p collect({ 1 => 2 }, [9])
p collect({ "a" => 2 }, [])
p collect(["a"], [9])

# an Array nothing else is stored into stays as it was
def total(m) = m.sum
def fwd(*a) = total(*a)
p fwd([1, 2])

# and taken out of the rest by a multiple assignment
def taken(*a)
  m, n = a
  m << "z"
  n << :s
  a
end
p taken([1], [2.5])

# with an argument after the splat
def push_before(m, n) = m << "x" << n
def hand_before(*a) = push_before(*a, 0)
p hand_before([9])
