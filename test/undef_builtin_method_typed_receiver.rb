class Array; undef_method :first; end
class String; undef_method :upcase; end
a = [3, 4]
begin; p a.first; rescue NoMethodError => e; puts e.message; end
p a.respond_to?(:first)
s = "abc"
begin; p s.upcase; rescue NoMethodError => e; puts e.message; end
p s.respond_to?(:upcase)
