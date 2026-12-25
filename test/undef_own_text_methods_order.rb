# After undef_method of a class's own to_s, inspect or hash, a call raises
# NoMethodError where the undef has run, and not before it. A later def of
# the name answers again. A subclass's undef leaves its superclass alone.
class C
  def to_s = "c"
  def hash = 1
end
d = C.new
puts d.to_s
def shown(x) = x.to_s
puts shown(d)

class C; undef_method :to_s, :hash; end
begin; puts d.to_s; rescue NoMethodError => e; puts e.message; end
begin; puts shown(d); rescue NoMethodError => e; puts e.message; end
begin; p d.hash; rescue NoMethodError => e; puts e.message; end
x = (d.to_s rescue "rescued")
puts x

class C; def to_s = "again"; end
puts d.to_s

class P; def to_s = "p"; end
class K < P; undef_method :to_s; end
begin; puts K.new.to_s; rescue NoMethodError => e; puts e.message; end
puts P.new.to_s

class Q; undef_method :inspect; end
begin; p Q.new.inspect; rescue NoMethodError => e; puts e.message; end
p Q.new.to_s.start_with?("#<Q")

c2 = C.new
if ARGV.empty?
  class C; undef_method :to_s; end
end
begin; puts c2.to_s; rescue NoMethodError => e; puts e.message; end
