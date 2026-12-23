# A module's method reads an instance variable that only the including class
# writes. The class's copy of the method is the one the C has, with @chunks
# an Array of Strings there; the module's own method has no function, so
# --warn-widen names none of its slots (the Makefile's infer-test compiles
# this with --warn-widen).
module Q
  def push_chunk(c)
    @chunks << c
    true
  end

  def shift_chunk
    @chunks.shift
  end
end

class S
  include Q

  def initialize
    @chunks = []
  end
end

s = S.new
p s.push_chunk("ab")
p s.shift_chunk
p s.shift_chunk
