# The FrozenError of an ivar write on a frozen object shows the object's
# inspect: an ivar that a write under a condition that did not run would
# have set nil is not listed.
class B
  def s
    @x = nil if ARGV.size > 99
    @x = 1
  end
end
begin
  B.new.freeze.s
rescue FrozenError => e
  p e.message.sub(/0x\h+/, "X")
end
class C
  def initialize = (@a = 1)
  def t
    @b = nil if ARGV.size > 99
    @b = 2
  end
end
begin
  C.new.freeze.t
rescue FrozenError => e
  p e.message.sub(/0x\h+/, "X")
end
c = C.new
c.t
p c.inspect.sub(/0x\h+/, "X")
