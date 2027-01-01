require_relative "framename"
obj = FrameName.new
p obj.who
p obj.what?
p FrameName.nested(obj)
p FrameName.nested(obj) { |o| o.what? }
p obj.from_block
class Elsewhere
  def forward = "forwarded"
end
p obj.forward(Elsewhere.new)
