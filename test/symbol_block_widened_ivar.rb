# A Symbol block argument read from an instance variable that a multiple assignment writes
@t, @r = :upcase, 1
p ["q"].map(&@t)

class ByParameter
  def set(x) = (@u, @v = x, 1)
  def go(s) = [s].map(&@u)
end
d = ByParameter.new
d.set(:reverse)
p d.go("aB")
d.set(:swapcase)
p d.go("aB")
d.set("DOWNCASE".downcase.to_sym)
p d.go("aB")

class BesideSplat
  def set = (@v, *@w = :swapcase, :capitalize, :size)
  def go(s) = [s].map(&@v)
end
e = BesideSplat.new
e.set
p e.go("aB")
