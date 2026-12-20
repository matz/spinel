# spinel: int64
# A block with no limit walks by Float unless both operands are small Integers.
(1r/2).step { |x| p x; break if x > 2 }
1.step(nil, 1r/2) { |x| p x; break if x >= 2 }
(2**65).step { |x| p x.class; break }
1.step(nil, 2**65) { |x| p x.class; break }
1r.step(-Float::INFINITY, -1) { |x| p x; break if x < 0 }
1.0.step([nil, 2].first, 1r) { |x| p x; break if x == 3 }
# A finite Rational walk stays exact. Integer walks stay integral.
1r.step(2r, 1r/2) { |x| p x }
1.step(nil, 2) { |x| p x; break if x > 3 }
# A present dynamic limit still goes through implicit Float conversion.
1.0.step([Complex(2, 0), :other].first, 1) { |x| p x }
begin
  1.0.step(["3", :other].first, 1) { |x| p x }
rescue TypeError => e
  p e.message
end
1.0.step([2.0, nil].first, Float::NAN) { p :unexpected; break }
1.0.step([3, nil].first, Rational(2**65, 3)) { |x| p x; break }
begin
  1.0.step([2, nil].first, nil) { |x| p x; break }
rescue TypeError => e
  p e.message
end
begin
  1r.step(3, Complex(1, 0)) { |x| p x; break }
rescue TypeError => e
  p e.message
end
# Reading just the first member need not compare the stride.
p 1.step(2, Complex(1, 0)).first
p (1r/2).step(2, nil).first
begin
  1r.step(to: 2, by: Complex(0, 0)) { |x| p x; break }
rescue ArgumentError => e
  p e.message
end
