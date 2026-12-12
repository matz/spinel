# A conversion of -Infinity to a Rational raises FloatDomainError naming
# its sign, as Float#to_r does; Float#rationalize names Infinity for either
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
n = -Float::INFINITY
f = [Float::INFINITY, n, Float::NAN]
puts t { n.to_r }
puts t { Rational(n) }
puts t { Rational(n, 3) }
puts t { Rational(3, n) }
puts t { rand(n) }
puts t { n.rationalize }
puts t { n.rationalize(0.1) }
f.each { |x| puts "#{t { x.to_r }} | #{t { Rational(x) }} | #{t { x.rationalize }} | #{t { rand(x) }}" }
