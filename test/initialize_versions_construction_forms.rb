# Every form that constructs an object runs the initialize version in
# effect where it runs: `send(:new)` and its spellings, a bare `new` in a
# class method (also one a subclass inherits), `self.class.new`, a
# default that reads the instance, and a construction before any
# initialize is defined. The constructor alone ran the last version.
class K
  attr_reader :v
  def initialize(a = 1) = @v = a
  def self.make = new
  def self.make1 = new(3)
  def again = self.class.new(4)
end
class L < K; end
class D
  attr_reader :v
  def dflt = 1
  def initialize(a = dflt) = @v = a
  def self.make = new
end
class N
  attr_reader :v
end
f = -> do
  [K.send(:new).v, K.public_send(:new, 3).v, K.__send__(:new).v,
   K.make.v, L.make.v, L.make.class, L.make1.v, L.new.again.v, L.new.again.class,
   D.make.v, D.send(:new).v, N.send(:new).v, (N.send(:new, 1).v rescue $!.class)]
end
p f.()
class K; def initialize(a = 2) = @v = a * 10; end
class D; def initialize(a = dflt + 1) = @v = a * 10; end
class N; def initialize(a = 5) = @v = a; end
class N; def initialize(a = 6) = @v = a * 10; end
p f.()

# A bare `new` or `x.class.new` before a later `def initialize` takes the
# BasicObject allocation path and does not run the later initialize.
class E
  attr_reader :v
  $e0 = new
end
$e1 = $e0.class.new
p [$e0.v, $e1.v]
class E
  def initialize = @v = :late
end
p [E.new.v, $e0.class.new.v]
