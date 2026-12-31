a = [1, nil, "x"]
b = [9]
a, b = b, a
b.push(:c)
p(a.to_h { |x| [x, 1] })
p(b.to_h { |x| [x, x.class] })
p(b.to_h { |x| break 7 if x.nil?; [x, 1] })
n = 0
b.to_h { |x| n += 1; [n, x] }
p n

class Own
  def __to_h_blk
    yield 3
  end
end
p Own.new.__to_h_blk { |n| n + 1 }
