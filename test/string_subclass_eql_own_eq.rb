class Always < String
  def ==(o) = true
end
class Lit < String
  def initialize(s) = (super(s); @r = 1)
end

a = [Always.new("a")]
b = [Always.new("b")]
p a.eql?(b)
p a == b
p Always.new("a").eql?(Always.new("b"))
p [Always.new("a"), Always.new("b")].uniq.size
p({ Always.new("a") => 1 }.key?(Always.new("b")))
x = [Lit.new("a")]
y = [Lit.new("a")]
p x == y, x.eql?(y), x.include?(Lit.new("a")), x.index(Lit.new("a"))
poly = [[Always.new("a"), 1], [Always.new("b"), "s"]]
p poly[0].eql?([Always.new("b"), 1])
p [[Always.new("a")]].eql?([[Always.new("b")]])
