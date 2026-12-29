# A superclass mismatch through a constant alias still raises at run time
# where the program also sends a computed method name.
class S; end
class U; end
X = U
class C < S; end
begin
  class C < X; end
rescue TypeError => e
  puts e.message
end
m = :upcase
p "a".send(m)
