# A class method the program defines on Struct or Data, called on a
# Struct.new / Data.define class (also through a local of two types).
def Struct.saved(x) = [self, x + 20]
R = Struct.new(:x)
k = R
k = 5 if ARGV.size > 99
p k.saved(1)
p R.saved(2)
p((R.later rescue :nm))
def Struct.later = [self, :l]
p R.later
class Struct
  def self.build(*a) = new(*a)
end
p R.build(3)
D = Data.define(:a)
def Data.dd = [self, :d]
p D.dd
class Sub < R
end
p Sub.later
p R.respond_to?(:later), Struct.later
