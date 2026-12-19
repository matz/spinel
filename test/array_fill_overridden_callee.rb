# An empty [] handed to a method a subclass overrides: the base pushes an
# Integer, the override keeps the Array in a global, and a String pushed
# through the global reaches the caller's Array.
class Taker
  def take(a)
    a << 1
    nil
  end
end
class Keeper < Taker
  def take(a)
    $g = a
    nil
  end
end
def pick(n) = n == 0 ? Taker.new : Keeper.new
xs = []
pick(0).take(xs)
pick(1).take(xs)
$g << "s"
p xs
