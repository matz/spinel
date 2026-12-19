# A Symbol block handed on with &blk to a method that yields two values:
# the Symbol's proc calls the method on the first with the second, through
# one forwarding method or two.
class Box
  def initialize(o, v)
    @o = o
    @v = v
  end

  def each
    yield @o, @v
  end
end

class Resp
  attr_accessor :body
  def tag(s) = "<#{s}>"
end

def fwd(box, &blk)
  box.each(&blk)
end

def fwd2(box, &b)
  fwd(box, &b)
end

r = Resp.new
fwd(Box.new(r, "x"), &:body=)
p r.body
fwd2(Box.new(r, "y"), &:body=)
p r.body
p fwd(Box.new(r, "z"), &:tag)
p fwd2(Box.new(r, "w"), &:tag)
begin
  fwd(Box.new(r, "v"), &:class)
rescue ArgumentError => e
  p e.class
end
def pairs(&b) = [[1, 2], [3, 4]].map(&b)
p pairs(&:first)
