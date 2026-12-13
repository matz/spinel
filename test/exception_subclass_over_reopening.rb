# A rescued exception takes the method on its own class before a
# method on a reopened ancestor.
class StandardError
  def number(x) = x + 1
end
class Specific < KeyError
  def number(x) = 999
end
p (raise Specific rescue $!).number(6)
p (raise RuntimeError rescue $!).number(4)
