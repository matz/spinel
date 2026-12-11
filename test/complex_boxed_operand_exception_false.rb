# Complex(x, exception: false) with a boxed x: nil for a Symbol, an Array, an
# object or a String that does not parse, as for one of known type; a String
# dividing by zero still raises, and a number converts
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
[:a, [1], Object.new, "zz", "1/0", "1+2i", 3, 2.5, nil].each do |x|
  puts "#{t { Complex(x, exception: false) }} | #{t { Complex(x) }}"
end
