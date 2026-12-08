# The same with a plain each over the seeded Array of objects and a map
# over the returned Float Array: the Float Array stays a FloatArray.
class Member
  def fit(nt)
    Array.new(nt, 0.5)
  end
end

def run(nt)
  members = Array.new(0) { Member.new }
  members << Member.new
  probs = Array.new(1, 0.0)
  c = 0
  members.each do |mem|
    pc = mem.fit(nt)
    probs[c] = pc[0]
    c += 1
  end
  probs
end

s = 0.0
p(run(4).map { |x| s += x })
puts s
