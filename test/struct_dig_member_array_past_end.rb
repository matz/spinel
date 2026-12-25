S = Struct.new(:items, :fs)
s = S.new([5], [1.5])
p s.dig(:items, [3, "x"][0])
p s.dig(:items, [0, "x"][0])
p s.dig(:items, 3)
p s.dig(:items, 0)
p s.dig(:fs, [3, "x"][0])
p s.dig(:fs, 0)
v = s.dig(:items, [1, "x"][0])
p v.nil?
w = s.dig(:items, 0)
p w + 1
