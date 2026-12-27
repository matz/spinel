# A protected class method called where an instance_eval or instance_exec
# block rebinds self: the block's self is the caller, a nested receiverless
# instance_exec keeps it, and a method of the program named instance_exec
# yields the block with the caller's self.
class Other; end
class K
  def self.saved(x) = x
  class << self
    protected :saved
  end
  def self.run1 = Other.instance_eval { K.saved(1) }
  def self.run2 = K.instance_eval { K.saved(2) }
  def self.run3 = [1].map { K.saved(3) }
end
p((K.run1 rescue :d1))
p((K.run2 rescue :d2))
p((K.run3 rescue :d3))
p((Other.instance_eval { K.saved(4) } rescue :d4))
p((K.instance_eval { K.saved(5) } rescue :d5))
p((K.instance_exec { K.saved(6) } rescue :d6))
p((K.saved(7) rescue :d7))

class R
  def self.saved(x) = x
  class << self
    protected :saved
  end
end
class Stranger; end
p((R.instance_exec { instance_exec { R.saved(11) } } rescue :d11))
p((R.instance_exec { self.instance_exec { R.saved(12) } } rescue :d12))
p((R.instance_exec { instance_exec { self.instance_exec { R.saved(13) } } } rescue :d13))
p((Stranger.instance_exec { instance_exec { R.saved(14) } } rescue :d14))
p((R.instance_eval { instance_eval { R.saved(15) } } rescue :d15))

class Y
  def self.saved(x) = x
  class << self
    protected :saved
    def instance_exec
      yield
    end
  end
end
p((Y.instance_eval { Y.instance_exec { Y.saved(21) } } rescue :d21))
p((Y.instance_eval { instance_exec { Y.saved(22) } } rescue :d22))
p((Y.instance_exec { Y.saved(23) } rescue :d23))

Row = Struct.new(:x)
class << Row
  def saved(*a, **k, &b) = new(*a, **k, &b)
  protected :saved
end
p((Row.instance_exec { instance_exec { self.instance_exec { Row.saved(32).x } } } rescue :d32))
