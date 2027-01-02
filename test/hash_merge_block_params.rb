# merge, merge! and update fill every kind of block parameter from the key and the two values

p({a: 1}.merge({a: 4}) { |k = 9, *x| [k, x] })
p({a: 1}.merge({a: 4}) { |k, a = 7, b = 8| [k, a, b] })
p({a: 1}.merge({a: 4}) { |k, a, b, c = 5| [k, a, b, c] })
p({a: 1}.merge({a: 4}) { |*k, b| [k, b] })
p({a: 1}.merge({a: 4}) { |k, m: 3| [k, m] })
p({"a" => "b"}.merge({"a" => "c"}) { |*x| x })

h = {"x" => 1}
h.merge!({"x" => 2, "y" => 5}) { |k, a = 0, *b| a + b.sum }
p h
h.update({"y" => 7}) { |*, b| b }
p h

def boxed(v) = v.merge({a: 2}) { |k = 0, a = 0, b = 0| [k, a, b] }
p boxed([{a: 1}, 3][0])

# the locals of a block over a copy of another kind hold what it is handed
p({"a" => 1}.merge({"a" => 2}) { |a, b, c| x = [b, c]; x })
p({"a" => 1}.merge({"a" => 2}) { |a, b, c| x = [b]; x.sum + c })
p({"a" => 1}.merge({"a" => 2}) { |a, b, c| x = {a => b}; x[a] + c })
