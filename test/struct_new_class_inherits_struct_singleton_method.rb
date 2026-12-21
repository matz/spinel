# A class Struct.new or Data.define builds, named by a constant, finds the
# singleton and instance methods the program defines on Struct or Data, through
# the constant and through a local that may hold another value
class Struct
  def hi = :hi
end
def Struct.saved(x) = x + 20
def Data.made = :made
R = Struct.new(:x)
D = Data.define(:a)
p R.saved(1), R.new(1).hi, D.made
k = R
k = 5 if ARGV.size > 99
p k.saved(2)
