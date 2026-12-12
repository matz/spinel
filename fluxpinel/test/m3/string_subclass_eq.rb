# An instance of a subclass of String is == and eql? by its bytes inside an
# Array, so a subclass that sets an instance variable (Arel's SqlLiteral)
# compares like a String.

class Lit < String
  def initialize(s) = (super(s); @r = 1)
end
class Plain < String; end
class Always < String
  def ==(o) = true
end
class Cmp < String
  include Comparable
  def <=>(o) = 0
end

a = Lit.new("foo")
p [Lit.new("foo")] == [Lit.new("foo")]
p [Lit.new("foo")] == [Lit.new("bar")]
p [a] == [a]
p [Lit.new("a")].eql?([Lit.new("a")])
p [Lit.new("a")].eql?([Lit.new("b")])
p [Plain.new("a")] == [Plain.new("a")]
p [Plain.new("a")].eql?([Plain.new("a")])
p [Lit.new("a")] == ["a"], ["a"] == [Lit.new("a")]
p [Lit.new("a")] == [Plain.new("a")]
p [1, [Lit.new("a")]] == [1, [Lit.new("a")]]
p({ k: [Lit.new("a")] } == { k: [Lit.new("a")] })
p({ Lit.new("a") => 1 }[Lit.new("a")])
p({ [Lit.new("a")] => 1 }[[Lit.new("a")]])
p [Lit.new("a")].include?(Lit.new("a"))
p [Lit.new("a")].include?("a")
p [Lit.new("a")].index(Lit.new("a"))
p [Lit.new("a"), Lit.new("a"), Plain.new("a")].uniq.size
p [Lit.new("a"), Lit.new("b")] - [Lit.new("a")]
p [Lit.new("a")].count(Lit.new("a"))
p [Always.new("a")] == [Always.new("b")]
p [Always.new("a")].include?(Always.new("b"))
p [Always.new("a")].eql?([Always.new("b")])
p [Cmp.new("a")] == [Cmp.new("b")]
p Lit.new("a").eql?(Lit.new("a")), Lit.new("a") == Lit.new("a")
