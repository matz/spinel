# A Hash literal that is an element of a mixed row, read back through a block
# parameter and given a value of another class, is widened for the store.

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

v = [[{ "foo" => "bar" }, 1]]
v.each { |pair| pair[0]["n"] = 5 }
p v

w = [[1, { "a" => "b" }]]
w.each { |n, h| h["k"] = n }
p w

h = { "x" => "y" }
rows = [[h, 1]]
rows.each { |a, n| a["z"] = n }
p rows, h

p [[{ "a" => "b" }, 2], [{ "c" => "d" }, 3]].map { |hh, n| hh["z"] = n; hh }

t = [[{"a" => "b"}, 1]]
t.each { |pair| pair[0]["z"] = pair[1] }
p t
p([[{"a" => "b"}, 1]].collect { |h, n| h["k"] = n; h })
t = [["ab".bytes, 0]]
t.each { |pair| b = pair[0]; b << "q" }
p t

fm_rows = [[{"a" => "b"}, 1]]
p fm_rows.filter_map { |h, n| h["k"] = n; h }
fl_rows = [[{"a" => "b"}, 1]]
p fl_rows.flat_map { |h, n| h["m"] = n; [h] }
ft_rows = [[{"a" => "b"}, 1]]
p ft_rows.filter { |h, n| h["f"] = n; true }
sl_rows = [[{"a" => "b"}, 1]]
p sl_rows.select { |h, n| h["s"] = n; true }
fw_rows = [[{"a" => "b"}, 1]]
p fw_rows.filter_map { |pair| pair[0]["w"] = pair[1]; pair }
