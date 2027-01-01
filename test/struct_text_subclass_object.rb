# inspect and to_s of a record's object of a subclass, held in a slot of the class above, name the object's class.
class T1 < Struct.new(:a)
  def self.mk(a) = new(a)
  def ins = inspect
  def tos = to_s
  def str = "<#{self}>"
  def pr = p(self)
  def pu = puts(self)
  def fm = format("%s %p", self, self)
end
class U1 < T1
  def self.mk(a) = super
end
class V1 < U1
  def to_s = "vee"
end
u = U1.mk(1)
p u.inspect, u.to_s, "#{u}", u.ins, u.tos, u.str, u.fm
u.pr
u.pu
puts u, u.inspect
u.display
puts
$stdout.puts u
print u, "\n"
puts [u].inspect, "x" + u.to_s, [u, 1].to_s, {u => u}.inspect
v = V1.new(2)
p v.tos, v.str, v.ins, v.fm
D1 = Data.define(:a) { def ins = inspect; def self.mk(a) = new(a); def st = "#{self}" }
class E1 < D1; def self.mk(a) = super; end
p E1.mk(1).inspect, E1.new(1).ins, E1.mk(2).to_s, E1.new(1).st, D1.new(1).ins
