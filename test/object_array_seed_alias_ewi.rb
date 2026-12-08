# An Array of objects seeded with `Array.new(0) { C.new }`, walked with
# each_with_index, whose block stores an element of a Float Array a method
# returns, while the caller walks the returned Float Array with a block:
# the Float Array stays a FloatArray (it used to be boxed, and every
# Array.new with it).
class Member
  def initialize(w)
    @w = w
  end

  def fit(nt)
    Array.new(nt) { |j| @w + j * 0.25 }
  end
end

def run(nt)
  members = Array.new(0) { Member.new(0.0) }
  members << Member.new(0.5)
  members << Member.new(1.5)
  probs = Array.new(members.length, 0.0)
  members.each_with_index do |mem, c|
    pc = mem.fit(nt)
    probs[c] = pc[nt - 1]
  end
  probs
end

s = 0.0
run(4).each { |x| s += x }
puts s
p run(2)
