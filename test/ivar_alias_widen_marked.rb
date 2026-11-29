# A local that aliases ivar Arrays and takes a foreign element widens those
# ivars, and the widening stays when the local's first write is a literal and
# a later write, in a while loop or a block, picks an ivar. Each class below
# writes the local through a different construct, then pushes a String,
# Symbol, Float or nil to it; the ivar Arrays the local aliased show the push.
class WhileWrite
  def initialize; @a = [0]; @b = [1]; end
  def run
    into = [9]
    i = 0
    while i < 2
      i += 1
      into = i == 1 ? @a : @b
    end
    into.push("wh")
    [@a, @b]
  end
end
p WhileWrite.new.run

class BlockWrite
  def initialize; @a = [0]; @b = [1]; end
  def run
    into = [9]
    [1, 2].each { |i| into = i == 1 ? @a : @b }
    into.push("e")
    [@a, @b, into]
  end
end
p BlockWrite.new.run

class NestedBlocks
  def initialize; @a = [0]; @b = [1]; end
  def run
    into = [9]
    [1].each { [1, 2].each { |i| into = i == 1 ? @a : @b } }
    into.push("nest")
    [@a, @b]
  end
end
p NestedBlocks.new.run

class PushInBlock
  def initialize; @a = [0]; @b = [1]; end
  def run
    into = [9]
    [1, 2].each { |i| into = i == 1 ? @a : @b; into.push("pb#{i}") }
    [@a, @b, into]
  end
end
p PushInBlock.new.run

# A nil arm, a push form other than push, and a Float
class NilArm
  def initialize; @a = [0]; @b = [1]; end
  def run
    into = [9]
    [3, 1, 2].each { |i| into = i == 1 ? @a : (i == 2 ? @b : nil) }
    into << 1.5
    into
  end
end
p NilArm.new.run

class Unshifted
  def initialize; @a = [0]; @b = [1]; end
  def run
    into = [9]
    [1, 2].each { |i| into = i == 1 ? @a : @b }
    into.unshift(nil)
    into << 1.5
    into.concat([:s])
    [@a, @b]
  end
end
p Unshifted.new.run

# Two locals written in one block, tail position
class TwoLocals
  def initialize; @a = [0]; @b = [1]; end
  def run
    x = [9]
    y = [8]
    [1, 2].each { |i| x = i == 1 ? @a : @b; y = i == 1 ? @b : @a }
    x.push("x")
    y.push(:y)
  end
  def out = [@a, @b]
end
t = TwoLocals.new
p t.run
p t.out

# Toplevel ivars
@a = [0]
@b = [1]
into = [9]
[1, 2].each { |i| into = i == 1 ? @a : @b }
into.push("tb")
p @a, @b

# The ivar Arrays stay Arrays of one kind when only Integers are pushed
class IntsOnly
  def initialize; @a = [0]; @b = [1]; end
  def run
    into = [9]
    [1, 2].each { |i| into = i == 1 ? @a : @b }
    into.push(5)
    [@a, @b]
  end
end
p IntsOnly.new.run
