# An empty [] a helper pushes Integers into, handed back by a method that
# walks it as a builder's last value, which the caller only sums: nothing
# pushes through the handed-back Array, so it stays an Integer Array.
def add(list, v) = list << v

def dump(list) = list.each { |x| puts x }

def mk
  xs = []
  add(xs, 1)
  add(xs, 2)
  dump(xs)
end

p mk.sum
