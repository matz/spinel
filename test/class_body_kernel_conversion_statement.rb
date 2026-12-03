# A bare Kernel conversion function or format in a class or module body
# runs where it stands, as CRuby runs the body: a valid one does nothing
# visible, an invalid one raises there.
module N
  Integer("12")
  Float("1.5")
  String(3)
  Array(nil)
  Hash([])
  Rational(1, 2)
  Complex(1, 2)
  format("%d", 1)
  sprintf("%s", "a")
  puts "N ran"
end

module M
  Integer("zz")
  puts "not here"
rescue ArgumentError => e
  puts "M: #{e.message}"
end

class C
  Float("x")
  puts "not here"
rescue ArgumentError => e
  puts "C: #{e.message}"
end

class D
  format("%d", "q")
rescue ArgumentError => e
  puts "D: #{e.message}"
end

class E
  Rational("1/0")
rescue ZeroDivisionError => e
  puts "E: #{e.message}"
end
p N, M, C, D, E
