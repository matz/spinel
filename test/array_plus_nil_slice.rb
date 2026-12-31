def attempt
  p yield
rescue TypeError => e
  p e.message
end

def add(k)
  a = [1, 2]
  f = [1.5, 2.5]
  s = %w[a b]
  m = [1, "b", :c]
  attempt { a + a[k..] }
  attempt { f + f[k..] }
  attempt { s + s[k..] }
  attempt { m + m[k..] }
  attempt { a += a[k..] }
  p a
end

add(9)
add(2)
add(1)
a = [1, 2]
b = a
a += []
p a, a.equal?(b)
f = [1.5]
f += []
p f
