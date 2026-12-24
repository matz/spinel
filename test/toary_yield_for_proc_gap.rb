class W; def to_ary = [1, 2]; end
def m
  yield W.new
end
m { |x, y| p [x, y] }
for u, v in [W.new]; p [u, v]; end
pr = proc { |x, y| [x, y] }
p pr.call(W.new)
