# A call that stands as a statement, one whose method returns nothing, and
# one that raises out of a loop over arrays: each leaves the arrays as
# the method left them.
$log = []

#: (Array[Integer] a, Integer i) -> void
def bump(a, i)
  a[i] += 10
  a << i if i.even?
  nil
end

#: (Array[Integer] a, Integer i) -> Integer
def check(a, i)
  raise ArgumentError, "bad #{i}" if a[i] > 25
  a[i]
end

#: (Array[Integer] a) -> Integer
def run(a)
  t = 0
  a.size.times do |i|
    bump(a, i)
    t += a[i]
  end
  t
end

# its value read too: nil, whatever the method did
#: (Array[Integer] a) -> Array[untyped]
def run_values(a)
  t = 0
  x = 1
  y = 1
  i = 0
  while i < 2
    x = bump(a, i)
    y = (bump(a, i))
    t += a[i]
    i += 1
  end
  [t, x, y]
end

#: (Array[Integer] a) -> Integer
def scan(a)
  t = 0
  i = 0
  while i < a.size
    t += check(a, i)
    i += 1
  end
  t
rescue ArgumentError => e
  $log << e.message
  -t
end

a = [1, 2, 3, 4]
p run(a)
p a
b = [1, 2]
p run_values(b)
p b
p scan([5, 10, 30, 1])
p $log
