# User-defined compound operator taking a String parameter (local and ivar).
class StrAcc
  attr_reader :buf
  def initialize(s)
    @buf = s
  end
  def +(s)
    s << "!"
    StrAcc.new(@buf + s)
  end
end

class StrAccBox
  attr_reader :acc
  def initialize(s)
    @acc = StrAcc.new(s)
  end
  def add(s)
    @acc += s
  end
end

acc = StrAcc.new(+"hi:")
tmp = +"go"
acc += tmp
p acc.buf
p tmp

box = StrAccBox.new(+"iv:")
tmp2 = +"run"
box.add(tmp2)
p box.acc.buf
p tmp2

# Compound ivar op-assign evaluates receiver before operand #to_str rebinds ivar.
class RebindAcc
  attr_reader :buf
  def initialize(s)
    @buf = s
  end
  def +(s)
    RebindAcc.new(@buf + s)
  end
end

class RebindToStr
  def initialize(owner)
    @owner = owner
  end
  def to_str
    @owner.rebind!
    GC.start
    +"arg"
  end
end

class RebindAccOwner
  attr_reader :acc
  def initialize
    @acc = RebindAcc.new(+"orig:")
  end
  def rebind!
    @acc = RebindAcc.new(+"rebound:")
  end
  def apply_str(s)
    @acc += s
    @acc.buf
  end
  def apply_boxed(xs)
    @acc += xs[0]
    @acc.buf
  end
end

p RebindAccOwner.new.apply_str(+"plain")
owner = RebindAccOwner.new
p owner.apply_boxed([RebindToStr.new(owner), 1])
