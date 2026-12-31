p [1, 2, 3].map { |x; y| y ||= x * 2 }
p [[1, 2], [3, 4]].map { |(a, b)| [b, a] }
p [[1, 2], [3], [4, 5, 6], 7].map { |a, b| [a, b] }
p [2, 3].each_with_index.map { |x, i| x + i }
p [1, 2, 3].inject { |s, x| s * x }
p [1, 2].map { |x| -> { x } }.map(&:call)
def emit = yield(1, 2, 3)
p emit { |_, _, c| c }
p emit { |a, *r| [a, r] }
p emit { |a, b, c, d = 4| [a, b, c, d] }
p emit { |a, b, c| [a, b, c] }
p emit { |_x, _x, z| [_x, z] }
