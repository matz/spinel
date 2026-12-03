# Complex.rect(re, im) with parts held in values of more than one type: each
# part keeps its class (a Float stays a Float), and a real Complex part is
# its real part.
p Complex.rect([2, "x"][0], [3.0, "x"][0])
p Complex.rect([2.0, "x"][0], [3, "x"][0])
p Complex.rect([2, "x"][0], [3, "x"][0])
p Complex.rect(2, [3.5, nil][0])
p Complex.rectangular([1.5, "x"][0], 0)
n = [1, "x"][0]
p Complex.rect(n + 0.0i, [2, "x"][0])
begin
  Complex.rect([Complex(1, 2), 1][0], [1, "x"][0])
rescue TypeError => e
  p e.message
end
