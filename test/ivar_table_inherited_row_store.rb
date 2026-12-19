# A table of Integer rows in an ivar (`@t[0][j]`) is read unboxed only when
# every row stored into it is one. A subclass's store of a String row
# counts: the read in the superclass may hold the subclass's instance.
class RowA
  def initialize
    @t = [nil, nil]
    fill
  end
  def fill = @t[0] = [1, 2]
  def g(j) = @t[0][j]
end
class RowB < RowA
  def fill = @t[0] = ["a", "b"]
end
p RowA.new.g(1), RowB.new.g(1)

