# A method_missing that hands its super a block of its own makes every name
# it is given one that comes with a block. One that assigns its block, in a
# nested block too, sends what it assigned.
class Target
  def wrapped(x) = block_given? ? yield(x) : "bare #{x}"
  def other(x) = block_given? ? yield(x) : "bare #{x}"
end
class Second
  def wrapped(x) = x
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk) = @t.public_send(name, *args, &blk)
  def respond_to_missing?(n, p = false) = true
end
class Wrap < Fwd
  def method_missing(name, *args, &blk)
    super(name, *args) { |x| "wrapped #{x}" }
  end
end
class Swap
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk)
    blk ||= proc { |x| "default #{x}" }
    @t.public_send(name, *args, &blk)
  end
  def respond_to_missing?(n, p = false) = true
end
class Late
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk)
    1.times { blk = proc { |x| "added #{x}" } } if args[0] == 7
    @t.public_send(name, *args, &blk)
  end
  def respond_to_missing?(n, p = false) = true
end
ts = [Target.new, Second.new]
p Fwd.new(ts[ARGV.size]).other(1)
p Wrap.new(ts[ARGV.size]).wrapped(2)
p Wrap.new(ts[ARGV.size]).other(3)
p Swap.new(ts[ARGV.size]).other(4)
p(Swap.new(ts[ARGV.size]).other(5) { |x| "given #{x}" })
p Late.new(ts[ARGV.size]).wrapped(6)
p Late.new(ts[ARGV.size]).wrapped(7)
class Inner
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk)
    out = []
    [proc { |x| "inner #{x}" }].each { |blk| out << @t.public_send(name, *args, &blk) }
    out
  end
  def respond_to_missing?(n, p = false) = true
end
p Inner.new(ts[ARGV.size]).wrapped(8)
