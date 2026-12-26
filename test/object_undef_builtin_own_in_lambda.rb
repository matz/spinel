# A lambda made after an undef in String runs after it: String#upcase is
# gone in its body, even with an undef of the top-level def's name in
# Object behind it.
def upcase = "top"
class Object; undef upcase; end
class String; undef upcase; end
f = -> { "x".upcase }
r = begin
  f.call
rescue NoMethodError
  :gone
end
p r
