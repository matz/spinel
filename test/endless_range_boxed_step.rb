# An endless Range walks with a step whose kind is known only at run time:
# a Float one yields Floats, a Rational one Rationals.
def walk(range, step)
  out = []
  range.step(step) { |x| break if out.size > 3; out << x }
  out
end
p walk((1..), [0.5, "a"][0])
p walk((1..), [2, "a"][0])
p walk((1...nil), [-2, "a"][0])

(1..).step([2, nil][0]) { |x| break if x > 5; p x }
(1..).step([-2.0, "a"][0]) { |x| break if x < -3; p x }
(3..nil).step([0.25, nil][0]) { |x| break if x > 3.5; p x }
(1..).step([1r / 2, nil][0]) { |x| break if x > 2; p x }
begin
  (1..).step([0, nil][0]) { |x| break }
rescue ArgumentError => e
  puts e.message
end
