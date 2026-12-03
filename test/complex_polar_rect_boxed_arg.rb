# Complex.polar and Complex.rect with an argument held in a value of more
# than one type: a Complex with a zero imaginary part is its real part, as
# for a typed one; one that is not real, or no number, is TypeError.
n = [1, "x"][0]
c = n + 0.0i
p Complex.polar(c)
p Complex.rect(c)
p Complex.polar([2.0, "x"][0])
p Complex.polar([2, "x"][0], [0, "x"][0])
d = [Complex(1, 2), 1][0]
begin
  Complex.polar(d)
rescue TypeError => e
  p e.message
end
begin
  Complex.rect(d)
rescue TypeError => e
  p e.message
end
[["x", 1][0], [nil, 1][0]].each do |bad|
  begin
    Complex.polar(bad)
  rescue TypeError => e
    p e.message
  end
end
p Complex.polar(c, [0, "x"][0])
p Complex.polar([2.0, "x"][0], 0)
p Complex.polar([2, "x"][0], 0)
p Complex.polar([2, "x"][0], Math::PI / 2)
p Complex.polar(2.0, [c, 1][0])
p Complex.polar(Complex(3, 0), [0, 1][0])
d = [Complex(1, 2), 1][0]
begin
  Complex.polar(d, 1)
rescue TypeError => e
  p e.message
end
begin
  Complex.polar(1, d)
rescue TypeError => e
  p e.message
end
