# A conversion method's default that calls super runs on the object
# converted, not on the caller's self, also where the conversion is made
# from a method of another class.
class P
  def initialize(v) = @v = v
  def to_int = @v
  def to_f = @v.to_f
end
class Ck < P
  def to_int(x: super()) = x + 10
end
class Cp < P
  def to_int(x = super()) = x + 20
end
class Fk < P
  def to_f(x: super()) = x + 0.5
end
class Caller < P
  def run(o) = Integer([o, 1][0])
  def runf(o) = Float([o, 1][0])
  def idx(o) = (0..40).to_a[[o, 1][0]]
end
c = Caller.new(1)
p c.run(Ck.new(3)), c.run(Cp.new(3)), c.runf(Fk.new(3))
p c.idx(Ck.new(3)), c.idx(Cp.new(3))
p Integer([Ck.new(4), 1][0]), Integer([Cp.new(4), 1][0]), Float([Fk.new(4), 1][0])
