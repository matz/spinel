# A blockless cycle on a boxed object of a class that includes Enumerable
# walks the elements its #each yields; one whose class does not is
# NoMethodError.
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    return enum_for(:each) unless block_given?
    @a.each { |x| yield x }
    self
  end
end
class Bare
  def each = yield(1)
end
def b(x) = [x, 1][0]
p b(Coll.new(1, 2, 3)).cycle.first(4)
p b(Coll.new(1, 2, 3)).cycle(2).to_a
p b(Coll.new).cycle(2).to_a
p b(Coll.new(1)).cycle(2.5).to_a
begin; b(Bare.new).cycle(2); rescue NoMethodError => e; p e.message; end
begin; b(Bare.new).cycle; rescue NoMethodError => e; p e.message; end
