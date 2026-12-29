a = [1, 5, 3]
p(a&.max((a = [9]; 1)) { |x, y| x <=> y })
p a
b = [4, 2]
p(b&.min((b = nil; 1)) { |x, y| x <=> y })
p b
n = nil
p(n&.max((n = [9]; 1)) { |x, y| x <=> y })
p n
@c = [7, 8]
p(@c&.max((@c = [0]; 2)) { |x, y| x <=> y })
p @c
