# Open object Ranges never compare their endpoints, so they must still build
# even when the endpoint class undefines an inherited #<=> (or defines none).
class Base
  def <=>(other) = 0
end

class Sub < Base
  undef <=>
end

class Plain
end

r1 = (Sub.new..)
r2 = (..Sub.new)
r3 = (Sub.new..nil)
r4 = (nil..Sub.new)
r5 = (Sub.new...)
r6 = (...Sub.new)
r7 = (Plain.new..)
r8 = (..Plain.new)

[r1, r2, r3, r4, r5, r6, r7, r8].each do |r|
  p [r.class, r.begin.class, r.end.class, r.exclude_end?]
end
