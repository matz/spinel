# String#initialize called through send writes the String, also where the
# program has its own String#replace or Object#itself.
class String
  def replace(x) = :custom
end
class Object
  def itself = :mine
end
s = +"a"
p s.replace("z")
p s.itself
p s.send(:initialize, "b") { 1 }
p s
p s.send(:initialize) { 1 }
p s.send(:initialize, "cc")
p s.send(:initialize)
p s

def refill(x) = x.send(:initialize, "in") { 3 }
u = +"u"
refill(u)
p u

begin
  "lit".send(:initialize, "b") { 1 }
rescue => e
  p e.class
end
