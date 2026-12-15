# spinel: rbs-seed-run
# A reader declared `-> Array[untyped]` pins the ivar it answers to the
# general Array, and the ivar's one write is a new Array of Integers that
# nothing else holds. The store converts it, as it does with no seed, so a
# push through the reader reaches the ivar's own Array. It was refused as
# a contradiction of the element kind (#4151), which holds only for an
# Array someone else may still hold.
class Box
  def initialize
    @rows = [1, 2, 3]
  end

  def rows
    @rows
  end
end

b = Box.new
p b.rows.length
b.rows << "x"
p b.rows
