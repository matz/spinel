require_relative "ancestry"
module Named
end
class Base
  include Named
end
class Child < Base
end
p Ancestry.parent(Child), Ancestry.parent(Base)
p Ancestry.parent(Object), Ancestry.parent(BasicObject), Ancestry.parent(Integer)
p Ancestry.ancestors(Child).first(3)
p Ancestry.ancestors(Named)
p Ancestry.ancestors(Integer).include?(Comparable)
class Custom < Base
  def self.ancestors = []
  def self.superclass = nil
end
p Ancestry.parent(Custom), Ancestry.ancestors(Custom).first(2)
p Ancestry.builtins
p Ancestry.same_parent(Child, Base), Ancestry.same_parent(Base, Object), Ancestry.same_parent(Float, Numeric)
p Ancestry.same_head(Child), Ancestry.same_head(Integer), Ancestry.same_head(Comparable), Ancestry.same_head(Range)
class Extended; extend Comparable; end
class Ordered; include Comparable; def <=>(other) = 0; end
p Ancestry.kind(Extended, Comparable), Ancestry.kind(1, Comparable), Ancestry.kind(Extended, Enumerable)
comparable = Ancestry.same(Comparable)
p Ordered <= comparable, Extended.is_a?(comparable), comparable.class
module Mixed; end
[Comparable, Kernel, Mixed].each do |mod|
  begin
    Ancestry.allocate(mod)
  rescue TypeError => error
    p error.class
  end
end
p Ancestry.allocate(String), Ancestry.allocate(Array)
