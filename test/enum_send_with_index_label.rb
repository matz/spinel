# A blockless Enumerable method called through send or public_send with a
# name held in a variable returns an Enumerator labeled with that method,
# and its stored with_index returns the method's result.
a = [3, 1, 2]

n = :find
e = a.send(n)
p e.inspect
p e.with_index { |x, i| x + i > 2 }

n = :min_by
e = a.public_send(n)
p e.inspect
p e.with_index { |x, i| x + i }

%i[filter_map flat_map partition group_by min_by max_by].each do |m|
  e = a.public_send(m)
  p e.inspect
  p(e.with_index { |x, i| m == :flat_map ? [x, i] : x + i })
end

h = {a: 1, b: 2}
m = :max_by
e = h.send(m)
p e.inspect
p e.with_index { |(k, v), i| v - i * 2 }
