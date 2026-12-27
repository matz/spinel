# An Array index a send of a computed name answers may be a Range: the store
# splices, slice! and [] take the span.
def put(a, k, v) = (a[k] = v)
xs = [1..2, "x", 1.0..2.5, 0, 1..]
w = [:[], :itself][ARGV.size]

[0, 3, 4].each do |i|
  c = [1, 2, 3, 4]
  put(c, xs.send(w, i), [7, 7, 7])
  p c
  c = [1, 2, 3, 4]
  c[xs.send(w, i)] = 9
  p c
  c = [1, 2, 3, 4]
  p c.slice!(xs.send(w, i)), c
  c = [1, "b", 3, 4]
  p c.slice!(xs.__send__(w, i)), c
  p [1, 2, 3, 4][xs.public_send(w, i)]
  p %w[a b c d].slice(xs.send(w, i))
end

c = [1, 2, 3, 4]
c[xs.send(w, 2)] = [8]
p c
begin
  c[xs.send(w, 1)] = 5
rescue TypeError => e
  puts e.message
end

h = { a: 1..2, b: 0 }
c = [1, 2, 3, 4]
c[h.dig(:a)] = [5]
p c
c = [1, 2, 3, 4]
c[h.values.find { |v| v != 0 }] = [6]
p c
