# Integer's &, | and ^ with a program object (its coerce answers the pair),
# a Rational or a Complex (TypeError), typed or boxed.
class Ten
  def coerce(other) = [other, 10]
end
p 3 & Ten.new
p 3 | Ten.new
p 6 ^ Ten.new
[Rational(3, 2), 2r, Complex(1, 1)].each do |x|
  begin
    p 1 & x
  rescue TypeError => e
    p e.message
  end
end
begin
  p 1 ^ Rational(1, 2)
rescue TypeError => e
  p e.message
end
