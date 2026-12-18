# Math.expm1 and Math.log1p with the wrong number of arguments raise CRuby's
# ArgumentError, as the other Math functions do; a right call still answers.
def try(label)
  yield
  puts "#{label}: ok"
rescue ArgumentError, NoMethodError => e
  puts "#{label}: #{e.class}: #{e.message}"
end
try("expm1 2 args") { Math.expm1(1, 2) }
try("log1p 2 args") { Math.log1p(9, 3) }
try("expm1 0 args") { Math.expm1 }
try("log1p 0 args") { Math.log1p }
puts Math.expm1(0.0)
puts Math.log1p(0.0)
puts Math.log1p(Math::E - 1).round(6)
