# The temporary String arm of each must leave the block parameter's
# widening trace intact, all the way back to the calls of visit.
class Box
  def accept(value) = value
  def visit(xs)
    r = Box.new
    xs.each { |item| r.accept(item) }
  end
end
Box.new.visit([1, 2])
Box.new.visit({ "a" => 3 })
