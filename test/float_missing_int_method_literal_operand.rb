# Float has no pow, digits, [], gcdlcm, ceildiv, upto or downto: a call of
# one raises NoMethodError whatever its operand, a literal that is no number
# included, where it raised the TypeError or ArgumentError Integer's method
# raises for that operand. Integer's own keep theirs.

def t
  yield
rescue NoMethodError, TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

t { p 5.0.pow("x") }
t { p 5.0.pow(nil) }
t { p 5.0.pow(2, "x") }
t { p 5.0.digits("x") }
t { p 5.0["x"] }
t { p 5.0.gcdlcm("x") }
t { p 5.0.ceildiv("x") }
t { p 5.0.upto("x") }
t { p 5.0.downto(nil) }
t { p 5.0.pow(2) }

t { p 5.pow("x") }
t { p 5.digits("x") }
t { p 5["x"] }
t { p 5.gcdlcm("x") }
t { p 5.ceildiv("x") }
t { p 5.0.round("x") }
t { p 5.0.divmod(nil) }
t { p 5.0.clamp("a", "b") }
