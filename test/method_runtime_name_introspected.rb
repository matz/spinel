# A Method captured by a run-time name and only asked its source_location
# (minitest's `o.method(o.name).source_location`) is called nowhere, so its
# arms' wrappers take no call. Sized for any count, they handed each
# candidate def the arguments of every call boxed: invert's inp widened, the
# Array it fills became a general one, and passing it on to mul, which
# mutates its Array[Integer], was refused.
class Field
  #: (Array[Integer], Array[Integer]) -> void
  def mul(o, a)
    o[0] = o[0] * a[0]
    nil
  end

  #: (Array[Integer], Array[Integer]) -> void
  def invert(o, inp)
    c = Array.new(2, 0)
    c[0] = inp[0]
    mul(c, c)
    o[0] = c[0]
    nil
  end
end

class Runnable
  attr_reader :name
  def initialize(n) = @name = n
  def test_a = 1
end

out = [0, 0]
Field.new.invert(out, [3, 0])
p out
o = [Runnable.new("test_a"), Field.new].first
p o.method(o.name).source_location.class
