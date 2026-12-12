# Kernel#Rational with two operands, one of which is no number: CRuby's
# TypeError "not an integer", where a Symbol read as 0 (ZeroDivisionError as
# the denominator) and an Array as its address; with exception: false nil
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
puts t { Rational(:a, 1) }
puts t { Rational(1, :a) }
puts t { Rational([1], 1) }
puts t { Rational(1, [1]) }
puts t { Rational(1, 1..2) }
puts t { Rational(Object.new, 1) }
puts t { Rational(1, Object.new) }
puts t { Rational("1", :a) }
puts t { Rational(2.5, :a) }
puts t { Rational(:a, nil) }
puts t { Rational(:a, "x") }
puts t { Rational(:a, 1, exception: false) }
puts t { Rational(1, :a, exception: false) }
[:a, [1], Object.new, 3, 2.5, "3", nil].each do |x|
  puts "#{t { Rational(x, 2) }} | #{t { Rational(2, x) }} | #{t { Rational(x, 2, exception: false) }} | #{t { Rational(2, x, exception: false) }}"
end
n = []
puts t { Rational((n << 1; :a), (n << 2; 1)) }
p n
