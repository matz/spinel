# Rational(x, exception: false) with an x that is no number answers nil, of
# known type or boxed, and a boxed String reads softly as one of known type
# does: text that is no number, or divides by zero, answers nil
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
puts t { Rational(:a, exception: false) }
puts t { Rational([1], exception: false) }
puts t { Rational(Object.new, exception: false) }
[:a, [1], Object.new, "zz", "1/0", "3/4", 3, 2.5, nil].each do |x|
  puts "#{t { Rational(x, exception: false) }} | #{t { Rational(x) }}"
end
