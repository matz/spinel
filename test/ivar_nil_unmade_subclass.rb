# A subclass whose initialize sets none of its parent's ivars, and calls no super: they are nil in its objects, however
# one is made, and a subclass nothing makes one of says nothing about its parent's

def show(o)
  a = o.st
  p [a, o.f, a.nil?]
end

# never made
class B0
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K0 < B0
  def initialize(x = 1) = (@x = x)
end
class L0 < B0; end
[B0.new, L0.new].each { |o| o.go; show(o) }

# new
class B1
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K1 < B1
  def initialize(x = 1) = (@x = x)
end
class L1 < B1; end
[B1.new, L1.new].each { |o| o.go; show(o) }
show(K1.new)

# a Class value
class B2
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K2 < B2
  def initialize(x = 1) = (@x = x)
end
class L2 < B2; end
[B2.new, L2.new].each { |o| o.go; show(o) }
def mk(k) = k.new
show(mk(K2))

# const_get
class B3
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K3 < B3
  def initialize(x = 1) = (@x = x)
end
class L3 < B3; end
[B3.new, L3.new].each { |o| o.go; show(o) }
show(Object.const_get(:K3).new)

# send
class B4
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K4 < B4
  def initialize(x = 1) = (@x = x)
end
class L4 < B4; end
[B4.new, L4.new].each { |o| o.go; show(o) }
show(K4.send(:new, 2))

# allocate
class B5
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K5 < B5
  def initialize(x = 1) = (@x = x)
end
class L5 < B5; end
[B5.new, L5.new].each { |o| o.go; show(o) }
show(K5.allocate)

# a subclass of it
class B6
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K6 < B6
  def initialize(x = 1) = (@x = x)
end
class L6 < B6; end
[B6.new, L6.new].each { |o| o.go; show(o) }
class M6 < K6; end
show(M6.new)

# its class method
class B7
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K7 < B7
  def initialize(x = 1) = (@x = x)
end
class L7 < B7; end
[B7.new, L7.new].each { |o| o.go; show(o) }
class K7; def self.make = new; end
show(K7.make)

# its body
class B8
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K8 < B8
  def initialize(x = 1) = (@x = x)
end
class L8 < B8; end
[B8.new, L8.new].each { |o| o.go; show(o) }
class K8; ONE = new; end
show(K8::ONE)

# a Method
class B9
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K9 < B9
  def initialize(x = 1) = (@x = x)
end
class L9 < B9; end
[B9.new, L9.new].each { |o| o.go; show(o) }
show(K9.method(:new).call)

# instance_eval
class B10
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K10 < B10
  def initialize(x = 1) = (@x = x)
end
class L10 < B10; end
[B10.new, L10.new].each { |o| o.go; show(o) }
show(K10.instance_eval { new })

# an alias
class B11
  def initialize
    @st = 0
    @f = 1.5
  end
  def go = (@st += 1)
  def st = @st
  def f = @f
end
class K11 < B11
  def initialize(x = 1) = (@x = x)
end
class L11 < B11; end
[B11.new, L11.new].each { |o| o.go; show(o) }
A11 = K11
show(A11.new)

# through the inherited hook, and an exception raised by its class
REG = []
class Hooked
  def self.inherited(k) = (super; REG << k)
  def initialize = @st = 0
  def st = @st
end
class Kid < Hooked
  def initialize = @x = 1
end
REG.each { |k| o = k.new; x = o.st; p x }
class E1 < StandardError
  def initialize(m = "a") = (super(m); @code = 3)
  def code = @code
end
class E2 < E1
  def initialize(m = "b") = @z = 1
end
begin; raise E2; rescue E1 => e; p e.code; end
begin; raise [E2][0], "x"; rescue E1 => e; p e.code; end
