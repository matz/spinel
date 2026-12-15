# Array#[] and #slice with an ArithmeticSequence answer every step-th
# element of its span, as an Array of the receiver's kind, or nil
a = [1, 2, 3, 4, 5]
p a[(1..).step(2)]
p a[(0..3).step(2)]
p a[(1...).step(3)]
p a[0.step(4, 2)]
p a[1.step(3)]
p a[(..3).step(2)]
p a[(-3..).step(2)]
p a[(0..10).step(1)]
p a[(6..).step(1)]
p a[(5..).step(2)]
p a[(-6..).step(1)]
p a[(4..0).step(-1)]
p a[(4..0).step(-2)]
p a[(..-2).step(-1)]
p a[(-1..).step(-2)]
p a[(3...0).step(-1)]
p a[(0..4).step(-1)]
p a[(0..4).step(10)]
p a[(2..2).step(3)]
p a[(1..0).step(2)]
p a[(1.0..).step(2)]
p a.slice((1..).step(2))
s = (1..).step(2)
p a[s]
begin
  p a[(0..9).step(2)]
rescue RangeError => e
  p e.message
end
begin
  p a[(-6..).step(2)]
rescue RangeError => e
  p e.message
end
begin
  p a[[1].each]
rescue TypeError => e
  p e.message
end
m = [1, :x, 3, 4, 5]
p m[(1..).step(2)]
p m[(4..0).step(-2)]
f = [1.5, 2.5, nil, 4.5]
p f[(0..).step(2)]
w = ["a", "b", "c"]
p w[(2..0).step(-1)]
n = [1, nil, 3]
p n[(0..).step(2)]
p n[(1..).step(2)]
Pt = Struct.new(:x)
o = [Pt.new(1), Pt.new(2), Pt.new(3)]
p o[(0..).step(2)].map(&:x)
