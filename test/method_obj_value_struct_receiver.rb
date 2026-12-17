# A Method of a builtin held by value -- a Float or String Range, a Complex,
# a Rational -- binds its receiver through the boxed wrapper, as an Integer
# Range's does: the C cast the struct to the self slot's pointer.
p (1.0..2.0).method(:min).call
p (1.0..2.0).method(:minmax).call
p (1.5..1.0).method(:minmax).call
p (1.0..).method(:begin).call
p ("a".."c").method(:to_a).call
p Complex(1, 2).method(:real).call
p Rational(1, 2).method(:numerator).call
m = (2.0..3.0).method(:include?)
p m.call(2.5)
p m.call(4.0)
begin
  (1.0...2.0).method(:minmax).call
rescue TypeError => e
  p e.message
end
begin
  (1.0..2.0).method(:minmax).call { |a, b| a <=> b }
rescue TypeError => e
  p e.message
end
p (1.0..2.0).method(:min).parameters
p (1.0..2.0).method(:include?).parameters
p (1.0..2.0).method(:include?).arity
p ("a".."c").method(:to_a).parameters
begin
  (1.0..2.0).method(:nope)
rescue NameError => e
  p e.message
end
