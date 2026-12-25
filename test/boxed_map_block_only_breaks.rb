# A block that ends in a break, given to a walk of a value of more than one
# type: the walk answers the break's value and collects nothing.
def bx(v) = [v, 1, nil][0]
p bx([1, 2]).map { |x| break x if x > 1; x }
p bx(["a", "b"]).map { |x| break "z" }
p bx([1.5]).collect { |x| break }
p bx([1, 2]).each_with_index.map { |x, i| break i }
p bx({a: 1}).map { |k, v| break k }
p bx([:a]).map { |x| break x }
p bx([[1]]).map { |x| break x }
p bx([1, 2]).select { |x| break x }
p bx([1, 2]).flat_map { |x| break [x] }
p bx(1..3).map { |x| break x * 2 }
by = "_by"
y = ["abc", 1][0]
begin
  y.public_send(("group" + by).to_sym) { |*| break 9 }
rescue NoMethodError => e
  p e.name
end
p [[1], 1][0].public_send(("group" + by).to_sym) { |*| break 9 }
