# A class header after a constant write whose value answers a Class.new through
# an expression (a method, an Array literal's element) reopens the built class.
def mk = Class.new { def b = 1 }
Err = mk
class Err; def k = 2; end
p Err.new.k, Err.new.b
p Err, Err.new.class == Err, Err.name
Arr = [Class.new { def c = 3 }][0]
class Arr; def d = 4; end
p Arr.new.c + Arr.new.d, Arr
def id(v) = v
Ex = id(Class.new(StandardError) { def b = 1 })
class Ex; def k = 2; end
p Ex.new.k, Ex.new.b, Ex.ancestors.include?(StandardError), Ex
begin
  raise Ex, "boom"
rescue StandardError => e
  p [e.class, e.message]
end
