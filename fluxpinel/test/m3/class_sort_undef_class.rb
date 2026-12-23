# a Class#<=> that the program undefined: sort and <=> raise NoMethodError
class Z; end
class Class; undef_method :<=>; end
def t
  p yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
t { [Z, Object].sort }
t { Z <=> Object }
t { [Z, Object].min }
