# Kernel#Complex with an operand that is no number: one operand is TypeError
# naming its class, two are "not a real", and exception: false answers nil
# where CRuby does (the second operand only)
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
puts t { Complex(:a) }
puts t { Complex([1]) }
puts t { Complex({a: 1}) }
puts t { Complex(1..2) }
puts t { Complex(:a, 1) }
puts t { Complex(1, :a) }
puts t { Complex(1, [1]) }
puts t { Complex(:a, exception: false) }
puts t { Complex([1], exception: false) }
puts t { Complex(1, :a, exception: false) }
puts t { Complex(:a, 1, exception: false) }
puts t { Complex(Object.new, exception: false) }
n = 0
puts t { Complex((n += 1; :a), (n += 10; 1)) }
p n
