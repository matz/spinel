# An undef_method of a builtin's method (Array#first, String#upcase,
# Integer#abs) and the calls around it.

# an alias made before the undef keeps the builtin's method
class Array; alias_method :f2, :first; undef_method :first; end
p [1, 2].f2
a = [3, 4]
p a.f2
class Array; def g = f2; end
p [5].g
begin; [1].first; rescue NoMethodError => e; puts e.message; end
class String; alias up2 upcase; undef upcase; end
p "ab".up2
begin; "x".upcase; rescue NoMethodError => e; puts e.message; end

# a method of a reopened builtin that calls the builtin's method: it runs
# before a later undef, and raises after it
class Integer
  def dbl = abs * 2
  def dbl2 = self.abs * 2
end
p 3.dbl, -4.dbl2
class Integer; undef_method :abs; end
begin; p 3.dbl2; rescue NoMethodError => e; puts e.message; end

