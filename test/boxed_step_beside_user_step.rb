# A blockless step of a number held boxed is its arithmetic sequence, also in
# a program with a step of its own.
class Stair
  def step(*args) = [:stair, args]
end

def at(i) = [12, 2.5, 2**70, Stair.new, (1..9), "s"][i]

p at(0).step(20, 4), at(1).step(20, 4), at(3).step(20, 4)
p at(0).step(20, 4).class, at(0).step(20, 4).to_a, at(1).step(20, 4).to_a
p at(0).step(2**65, 2**66), at(0).step(2**65, 2**66).to_a
p at(2).step(2**71, 2**70), at(2).step(2**71, 2**70).to_a
p at(0).step(by: 2, to: 16), at(3).step(by: 2, to: 16)
p at(0).step(20), at(0).step(20).size, at(3).step(20)
p at(4).step(2), at(4).step(2).to_a
at(0).step(20, 4) { |x| p x }

begin
  at(5).step(20, 4)
rescue NoMethodError => e
  puts e.message
end
