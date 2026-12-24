class Rational; def foo(x = 1); "r#{x}"; end; end
class Complex; def foo(x = 1); "c#{x}"; end; end
p Rational(1,2).foo, Complex(1,2).foo
p Rational(1,2).respond_to?(:foo)
p 1.respond_to?(:foo)
v = [Rational(1,2), Complex(1,2), 3, "s"]
p v.map { |q| q.respond_to?(:foo) }
