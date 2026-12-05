# A by-value class whose initialize versions take a default that calls a
# method of self: the version entry's arm fills the default on the
# object's pointer, as the initialize it calls takes it. The arm read the
# pointer as the object, and the C did not build.
class D
  attr_reader :v
  def dflt = 1
  def initialize(a = dflt) = @v = a
end
f = -> { [D.new.v, D.new(3).v] }
p f.()
class D; def initialize(a = dflt + 1) = @v = a * 10; end
p f.()
