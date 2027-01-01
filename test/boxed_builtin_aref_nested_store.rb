# x[i][j] = v where x is boxed and is no Array or Hash: its own [] answers
# the receiver of the store, or raises for having none.
def t
  p yield
rescue NoMethodError => e
  puts e.message
end

row = [1, 2]
xs = ["abc".dup, proc { |i| i == 1 ? row : nil }, "abc".match(/(.)(.)/), [[1, 2]], { 1 => [5, 6] }, nil, 3.5, 1..3]
t { xs[0][0][0] = "z"; xs[0] }
t { xs[0][0][0, 1] = "z"; xs[0] }
t { xs[0][0][0..0] = "z"; xs[0] }
t { xs[1][1][0] = 8; row }
t { xs[1][1][1] = "w#{row[0]}"; row }
t { xs[1][0][0] = 8 }
t { xs[2][1][0] = "z"; xs[2][1] }
t { xs[3][0][1] = 9; xs[3] }
t { xs[4][1][1] = 9; xs[4] }
t { xs[5][0][0] = 1 }
t { xs[6][0][0] = 1 }
t { xs[7][0][0] = 1 }

# the read runs once, ahead of a key and a value that read what it changed
def up(v) = ($last = v)
$n = 0
cells = [0, 0]
fresh = Hash.new { |h, k| $n += 1; [0, 0] }
kept = Hash.new { |h, k| $n += 1; h[k] = [0, 0] }
ys = [proc { |i| $n += 1; cells }, fresh, kept, [["abc".dup, "def".dup]]]
ys[0][0][0] = $n
p cells, $n
ys[0][0][$n - 1] = "#{$n}"
p cells, $n
ys[0][0][0, 1] = [$n]
p cells, $n
ys[0][0][1] = up(7)
p cells, $n
ys[1][5][1] = up(7)
p fresh, $n
ys[2][5][1] = $n
p kept, $n
ys[3][0][0][0] = up("J")
ys[3][0][1][0, 2] = $last
p ys[3]
