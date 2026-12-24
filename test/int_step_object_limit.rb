# Integer#step given a limit that is an object of the program's compares it,
# as CRuby's step does, and does not convert it by its to_int.
class N
  def to_int = 2
end
p((1.step(N.new).to_a rescue $!))
p((1.step(N.new) { |i| p i } rescue $!))
p((1.step(N.new, 1).to_a rescue $!))
p((1.0.step(N.new).to_a rescue $!))
p((1.step(nil).first(2) rescue $!))
p 1.step(3).to_a
