# A Hash or Array literal nested inside a mixed Array and read through an
# iterator's block parameter (destructured or indexed) widens for stores of
# another value or key class.

t = [[{ "foo" => "bar" }, 1]]
t.each do |b, w|
  b["barg"] = { "blah" => "bar" }
  p b
end

u = [[{ "foo" => "bar" }, 1]]
u.each do |pair|
  b = pair[0]
  b["barg"] = [1]
  p b
end

u2 = [[{ "foo" => "bar" }, 1]]
u2.each do |pair|
  pair[0]["barg"] = [1]
  p pair[0]
end

# second destructured position and key-class widening
t2 = [[1, { "foo" => "bar" }]]
t2.each do |w, b|
  b[:sym] = 2
  p b
end

# three destructured parameters with independent hashes
t3 = [[{ "foo" => "bar" }, { "x" => "y" }, [:a]]]
t3.each do |b, a, f|
  b["k"] = 1
  a[:s] = 2
  p [b, a]
end

# each_with_index (destructured tuple and indexed pair)
ewi1 = [[{ "foo" => "bar" }, 1]]
ewi1.each_with_index do |(b, w), i|
  b["k"] = [i]
  p b
end

ewi2 = [[{ "foo" => "bar" }, 1]]
ewi2.each_with_index do |pair, i|
  b = pair[0]
  b["k"] = [i]
  p b
end

# map destructuring and deeper nesting
m1 = [[{ "foo" => "bar" }, 1]]
p m1.map { |b, w| b["k"] = [1]; b }

deep = [[[{ "foo" => "bar" }, 1], 2]]
deep.each do |a, _|
  b = a[0]
  b["k"] = [1]
  p b
end

# constant outer array
CONST_ROWS = [[{ "foo" => "bar" }, 1]]
CONST_ROWS.each do |b, w|
  b["k"] = [1]
  p b
end

# Hash each and each_value yielding nested Hash values
h1 = { a: { "foo" => "bar" } }
h1.each do |k, v|
  v["k"] = [1]
  p v
end

h2 = { a: { "foo" => "bar" } }
h2.each_value do |v|
  v["k"] = [1]
  p v
end

# inner Array widened via indexed block parameter
arr_rows = [[[1, 2], "x"]]
arr_rows.each do |pair|
  a = pair[0]
  a << "y"
  p a
end
