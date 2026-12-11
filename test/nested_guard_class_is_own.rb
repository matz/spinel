# A class named Proc, Regexp, Rational or Complex inside a module is a
# new class (M::Proc). Its methods stay on it, and the builtin class
# keeps its own methods.
module M
  class Proc
    def initialize(t) = @t = t
    def t = @t
  end

  class Regexp
    def initialize(t) = @t = t
    def t = @t
  end

  class Rational
    def initialize(t) = @t = t
    def t = @t
  end

  class Complex
    def initialize(t) = @t = t
    def t = @t
  end
end

p M::Proc.new(1).t, M::Regexp.new(2).t, M::Rational.new(3).t, M::Complex.new(4).t
p proc { |x| x + 1 }.call(1), /a/.match?("cat"), Rational(1, 2), Complex(1, 2)
