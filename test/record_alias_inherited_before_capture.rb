def Struct.saved(x) = x + 20
R = Struct.new(:x)
k = R; p k.saved(1)
class << R
  alias saved []
end
p R.saved(2).x
