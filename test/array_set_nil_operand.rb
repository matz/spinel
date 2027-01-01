def attempt
  p yield
rescue TypeError => e
  p e.message
end

def sets(k)
  a = [3, 3, 1]
  b = a[k..]
  attempt { a & b }
  attempt { a | b }
  attempt { a.intersect?(b) }
  attempt { a.union(b) }
  attempt { a.union(a, b) }
  attempt { a.intersection(b) }
  p a.union
  f = [1.5, 2.5]
  attempt { f & f[k..] }
  attempt { f | f[k..] }
  attempt { f.intersect?(f[k..]) }
  s = %w[a b]
  attempt { s & s[k..] }
  attempt { s | s[k..] }
  attempt { s.intersect?(s[k..]) }
  m = [1, "x", nil]
  attempt { m & m[k..] }
  attempt { m | m[k..] }
  attempt { m.intersect?(m[k..]) }
end

sets(9)
sets(1)

# an empty literal operand is an empty Array
e = [1, 2]
p e & [], e | [], e.intersect?([]), e.union([], [3]), e.intersection([], [1])
f = ["a", 1]
p f & [], f | [], f.intersect?([]), f.union([], [2])
e &= []
p e
