# `remove_method` of a method a builtin class has of its own: the class is
# left without it, until a def in the same body gives it another.
def t = (yield rescue $!.class)
def up(x) = t { x.upcase }

p up("q"), up(["q", 1][0])
class String
  remove_method :upcase
  def upcase = "mine"
end
p up("q"), up(["q", 1][0]), "q".respond_to?(:upcase)

class String
  self.remove_method "strip" if method_defined?(:strip)
  def strip = "text"
end
p "q".strip, ["q", 1][0].strip

class String
  remove_method(:swapcase, :center)
end
x = ["q", 1][0]
p t { "q".swapcase }, t { x.center(3) }, x.respond_to?(:center)
p String.method_defined?(:swapcase), String.instance_methods(false).include?(:center)
p t { "q".send(:swapcase) }

# a method the program wrote over the builtin's is removed as well
class String; def b = 6; end
def bytes(x) = t { x.b }
p bytes("q"), bytes(x)
class String; remove_method :b; end
p bytes("q"), bytes(x)

class Array
  remove_method :sum
  def sum(*) = 9
end
class Integer; remove_method :pred; end
p [1, 2].sum, [[1, 2], nil][0].sum, t { 3.pred }, t { [3, "a"][0].pred }
class Integer
  remove_method :digits
  def digits = [:mine, self]
end
p 12.digits, [2**70, "a"][0].digits

# a class of the program that has the name keeps its own
class Own; def pred = :own; end
p Own.new.pred
class Str < String; end
p t { Str.new("a").swapcase }, Str.new("a").respond_to?(:center)
