# An inherited class method that ends in a bare `new` is copied into a
# subclass that calls it, and its return was pinned to that subclass. An
# explicit return of another class's instance ahead of the `new` (as
# ruby/matrix's `return Matrix.empty if size == 0` in Matrix.diagonal) was
# then returned through the subclass's pointer type, which the C compiler
# rejected. The two are joined now.
class Base
  def self.empty = Base.new
  def self.make(n)
    return Base.empty if n == 0
    new
  end
end
class Sub < Base; end
p Sub.make(1).class
p Sub.make(0).class
p Base.make(1).class
