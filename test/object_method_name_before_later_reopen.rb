# a builtin Object method called before a later reopening defines the class's
# own: the builtin answers until the reopening runs, the class's after

class C
end
c = C.new
p c.frozen?
p c.nil?
p c.is_a?(Integer)
p c.instance_of?(C)

def ask(o) = [o.frozen?, o.nil?]
p ask(c)

class C
  def frozen? = :mine
  def nil? = :mine
  def is_a?(k) = :mine
  def instance_of?(k) = :mine
end
p c.frozen?, c.nil?, c.is_a?(Integer), c.instance_of?(C)
p ask(c)
p ask(C.new)

class D
  def eql?(o) = :early
end
d = D.new
p d.eql?(d)
p d.frozen?
class D
  def frozen? = :late
end
p d.frozen?
