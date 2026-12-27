# A Struct.new or Data.define class's own class method defined after a call
# of its name: the call before it meets the method the class inherits from
# a reopened Struct or Data, as a plain class's call meets its superclass's.
def Struct.t(x) = x + 20
R = Struct.new(:x)
k = R
p k.t(1)
p R.t(1)
class << R
  def t(x) = x
end
p R.t(2)
p k.t(3)

S = Struct.new(:a)
p S.t(4)
def S.t(x) = x * 10
p S.t(5)

class Data
  def self.u(x) = x - 1
end
D = Data.define(:v)
p D.u(7)
class << D
  def u(x) = [x]
end
p D.u(8)

class Struct
  def w = :struct
end
W = Struct.new(:a)
w = W.new(1)
p w.w
class W
  def w = :own
end
p w.w
