# A method the program's Integer reopening defines answers for a Bignum
# held in a boxed value (read out of a mixed Array or a Hash) as it does
# for a machine Integer and for a Bignum typed as one.
class Integer
  def bit_length = :mine
  def twice = self * 2
  def plus(n, scale = 1) = self + n * scale
  def tag = self > 0 ? :pos : :neg
end

class Box
  def twice = :box
end

p (2**100).bit_length
p [2**100, "s"][0].bit_length
p({ k: 2**100 }[:k].bit_length)
p [5, "s"][0].bit_length

p [2**100, "s"][0].twice
p [7, "s"][0].twice
p [2**100, Box.new][0].twice
p [2**100, Box.new][1].twice
p({ k: -(2**90) }[:k].twice)

calls = 0
bump = -> { calls += 1; 3 }
p [2**80, "s"][0].plus(bump.call)
p [2**80, "s"][0].plus(1, 10)
p [4, "s"][0].plus(bump.call, 2)
p calls

p [2**70, "s"][0].tag
p [-(2**70), "s"][0].tag

vals = [2**65, 3, "x", -(2**65)]
vals.each do |v|
  next unless v.is_a?(Integer)
  p v.twice
end
