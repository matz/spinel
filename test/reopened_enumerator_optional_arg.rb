# a method the program gives Enumerator takes an argument of another class than its default's
class Enumerator
  def tagged(n = 0) = [n, size]
end
e = [1, 2].each
p e.tagged("x"), e.tagged(3), e.tagged
