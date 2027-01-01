# An operator that the program gives Complex takes the number beside it, as a
# Complex.
class Complex
  def <(o) = abs < o.abs
end

v = [2.5, 3, 2i, Complex(3, 4), nil]
p v[0] < v[2], v[1] < v[3], v[2] < v[3]
p 2.5 < Complex(3, 4)
begin
  v[0] > v[2]
rescue NoMethodError => e
  puts e.message
end
