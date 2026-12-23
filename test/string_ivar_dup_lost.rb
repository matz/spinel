class String
  def tag = @tag
  def tag!(v) = (@tag = v; self)
end
def copy(x) = x.dup
s = +"abc"
s.tag!(1)
t = s.dup
p t.tag
p copy(s).tag
p [s.dup][0].tag
p({a: s.dup}[:a].tag)
p s.clone(freeze: false).tag
