# The same in a class whose subclass calls the inherited class method: the
# definer names the base class, and replaces its `w` from the start, refused.
class Base
  def self.w = 1
  def self.stub = Base.define_singleton_method(:w) { 2 }
end
class Derived < Base; end
p Derived.w
Derived.stub
p Derived.w, Base.w
