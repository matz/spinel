# The own method's yields and the builtin's arguments share the block.
class Array
  def instance_exec(*) = (yield nil)
end
[[1], true, "s"].each { |o| p o.instance_exec(7) { |x, y| [x, y] } }
