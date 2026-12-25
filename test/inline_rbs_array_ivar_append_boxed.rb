# spinel: needs-rbs-parser
# `@x += [value]` where a signature types @x as an Array of one kind and the
# value is boxed: the right side is an Array of boxed values, and the append
# was refused ("ivar += with a mismatched array kind"). `-=`, `&=` and `|=`
# take the same Array.
class Track
  # @rbs @passed: Array[Integer]
  # @rbs @names: Array[String]
  # @rbs @rates: Array[Float]

  def initialize
    @passed = []
    @names = []
    @rates = []
  end

  #: (Integer) -> void
  def pass(id)
    @passed += [id]
  end

  def name(name) = @names += [name, "end"]
  def rate(rate) = @rates += [rate]
  def drop(id) = @passed -= [id]
  def keep(id) = @passed &= [id, 8]
  def join(id) = @passed |= [id, 8]

  #: () -> Array[Integer]
  def passed = @passed

  #: () -> Array[String]
  def names = @names

  #: () -> Array[Float]
  def rates = @rates
end

given = {"a" => 7, "b" => "text", "c" => 1.5}
track = Track.new
before = track.passed
track.pass(given["a"])
track.pass(8)
p track.passed, before
track.name(given["b"])
track.rate(given["c"])
p track.names, track.rates
track.drop(given["a"])
p track.passed
track.join(given["a"])
p track.passed
track.keep(given["a"])
p track.passed
track.drop(given["b"])
p track.passed

# the converted Array is held while the next ones are made
300.times { |i| track.pass(i.even? ? given["a"] : i) }
p track.passed.size, track.passed.sum
