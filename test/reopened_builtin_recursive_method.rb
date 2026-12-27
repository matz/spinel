# A method of a reopened builtin class that calls itself on a value of the
# class builds without optimization too: it is no function to force inline.
class String
  def again(n) = n == 0 ? self : (self + "x").again(n - 1)
end
class Integer
  def down = self <= 0 ? 0 : (self - 1).down
end
p "a".again(3), 5.down
