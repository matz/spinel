# An alias of an Object method a program class does not define answers as
# the method does, frozen? among them.
class Point
  alias_method :fz, :frozen?
  alias oid object_id
  alias same equal?
  alias me itself
end
pt = Point.new
p pt.fz
p pt.oid == pt.object_id
p pt.same(pt), pt.same(Point.new)
p pt.me.equal?(pt)
pt.freeze
p pt.fz
p pt.fz { :ignored }
