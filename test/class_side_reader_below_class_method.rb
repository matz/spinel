# A class-side attr_reader of a subclass stands in front of a class method
# of the same name its superclass defines: a call on the subclass reads the
# subclass's ivar, as in CRuby.
class P
  def self.saved(*a) = new(*a)
end
class Q < P
  class << self
    attr_reader :saved
    def build = saved
  end
  @saved = :q
end
p Q.build
p Q.saved
p P.saved.class

R = Struct.new(:x)
class << R
  def tag(*a, **k, &b) = new(*a, **k, &b)
end
class C < R
  class << self
    attr_accessor :tag
    def build = tag
  end
  @tag = :child
end
p C.build
C.tag = :set
p C.tag
p R.tag(1).x
