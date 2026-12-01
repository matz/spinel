# Kernel#Float, #Complex, #Integer, and #Rational called on a nullable String
# holding nil must match CRuby's TypeError / ArgumentError classes and messages
# (and return nil with exception: false).

x = "123"
x = ARGV.empty? ? nil : "123"

def capture
  yield
rescue Exception => e
  [e.class, e.message]
end

p [:float_nil, capture { Float(x) }]
p [:float_nil_soft, Float(x, exception: false)]
p [:complex_nil, capture { Complex(x) }]
p [:complex_nil_soft, Complex(x, exception: false)]
p [:rational_nil, capture { Rational(x) }]
p [:rational_nil_soft, Rational(x, exception: false)]
p [:rational_bad_den_soft, Rational("1/", exception: false)]
p [:rational_zero_den_soft, Rational("1/0", exception: false)]
p [:rational_trail_soft, Rational("1x", exception: false)]
p [:integer_nil, capture { Integer(x) }]
p [:integer_nil_base0, capture { Integer(x, 0) }]
p [:integer_nil_base10, capture { Integer(x, 10) }]
p [:integer_nil_soft, Integer(x, exception: false)]
p [:integer_nil_base10_soft, Integer(x, 10, exception: false)]

y = ARGV.empty? ? "3.5" : nil
p [:float_ok, Float(y)]
z = ARGV.empty? ? "2+3i" : nil
p [:complex_ok, Complex(z)]
