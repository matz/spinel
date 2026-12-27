# A method of a module included at the top level runs on any object, main
# too, and keeps its instance variables on that object through the
# reflective reads and writes. One among a multiple assignment's targets is
# written after the others, which another target that is a call (`$box.b`)
# would then run ahead of: it is refused, naming its line.
module Pair
  def pair
    @a, $box.b = yield, 2
    :ok
  end
end

Box = Struct.new(:b)
$box = Box.new
include Pair
p pair { 1 }
