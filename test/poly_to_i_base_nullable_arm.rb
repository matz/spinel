# A boxed receiver's to_i(16) whose dispatch set holds a zero-arity to_i
# that can answer nil (Stamp's): the call is typed nullable and its consumer
# takes the nullable form, while the String arm answers a plain Integer.
class Stamp
  def initialize(v) = @value = v
  def to_i = @value
end

class Box
  def [](i, n = 1) = Stamp.new(n > 1 ? i : nil)
  def length = 2
  def to_i = "box"
end

def code_of(ref)
  code = ref[0] == "x" ? ref[1, ref.length - 1].to_i(16) : ref.to_i
  code.is_a?(Integer) ? code : code.inspect
end

p Stamp.new(nil).to_i
p code_of(["x41", Box.new][0])
p code_of(["65", Box.new][0])
p code_of(["x41", Box.new][1])
