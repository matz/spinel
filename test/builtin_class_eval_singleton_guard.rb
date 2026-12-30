def install
  Rational.class_eval do
    def self.build(n, d) = Rational(n, d)
  end
  Complex.class_eval do
    def self.build(r, i) = Complex(r, i)
  end
  Regexp.class_eval { def self.pattern = /./ }
end

def check
  p Rational.respond_to?(:build), Complex.respond_to?(:build), Regexp.respond_to?(:pattern)
  p Rational.build(1, 2), Complex.build(1, 2), Regexp.pattern
rescue NoMethodError => e
  p e.name
end

check
p install
check
