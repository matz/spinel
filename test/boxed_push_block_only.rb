b = proc { puts "called" }
x = [[1], "s", {a: 1}].first
p x.push(&b)
