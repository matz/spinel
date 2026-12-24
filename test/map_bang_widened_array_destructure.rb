a = [1, 2, 3]
a.map! { |v| v == 1 ? :w : v }
x, y = a
p x, y
