def build
  a = [1, 2]
  b = [3]
  [a, b]
end

x, y = build
p x.sum + y.sum

A, B = build
p A[0] + B[0]

def split_sum
  l, r = build
  l.sum * 10 + r.sum
end
p split_sum
