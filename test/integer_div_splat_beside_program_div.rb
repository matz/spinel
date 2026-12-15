# A send by a computed name reaches Integer#div with its arguments splatted,
# while the program defines a `div` of its own: the splat holds the one
# divisor, and a wrong count is the ArgumentError CRuby raises.
class Calc; def div(a, b = 1) = a / b; end
def f(x, *r) = x.div(*r)
p f(7, 2)
p f(7, 2.5)
begin; f(7); rescue ArgumentError => e; puts e.message; end
begin; f(7, 1, 2); rescue ArgumentError => e; puts e.message; end
p Calc.new.div(9, 3)
g = lambda { |x, *r| x.public_send(ARGV[0] ? ARGV[0].to_sym : :div, *r) }
p g.call(7, 2)
p g.call(Calc.new, 8, 2)
