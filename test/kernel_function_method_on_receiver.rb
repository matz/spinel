# A Method of a Kernel function taken with a receiver written out: `method`
# finds the private function, and the Method calls it. public_method does not
# find a private method.
o = Object.new
p o.method(:format).call("%d", 1)
p o.method(:rand).call(1)
p self.method(:sprintf).call("%x", 255)
p o.method(:Integer).call("12")
p o.method(:Integer).call("ff", 16)
p 5.method(:format).call("%d", 3)
p [1].method(:format).call("%05d", 42)
class KfmrA; end
p KfmrA.new.method(:format).call("%d", 2)
begin
  o.public_method(:format)
  p :no
rescue NameError => e
  p e.class, e.message
end
begin
  5.public_method(:rand)
rescue NameError => e
  p e.message
end

# a value that may be a Random captures Random#rand, another Kernel's rand
[Object.new, Random.new(3)].each { |x| p x.method(:rand).call(1) }
p Random.new(1).method(:rand).call(1)
# an IO's own puts, Kernel's on another object
[Object.new, $stdout].each { |y| y.method(:puts).call("hi") }

# a class of the program that defines the name captures its own
class KfmrFmt
  def format(*a) = "own"
end
p KfmrFmt.new.method(:format).call(1)
f = [KfmrFmt.new, Object.new]
f.each { |v| p v.method(:format).call("%d", 7) }
def kfmr_make = Object.new
p kfmr_make.method(:sprintf).call("%s-%s", 1, 2)

# a Method kept, then called: each value's own, or Kernel's
ms = [KfmrFmt.new, Object.new].map { |v| v.method(:format) }
ms.each { |m| p m.call("%d", 8) }
rs = [Object.new, Random.new(2)].map { |v| v.method(:rand) }
rs.each { |m| p m.call(1) }
f.each do |v|
  p v.public_method(:format).call("%d", 1)
rescue NameError => e
  p e.message
end
