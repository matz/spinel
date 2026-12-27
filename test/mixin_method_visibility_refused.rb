# A call of an Enumerable or Comparable method the class makes private or
# protected raises, by the word that stands where the call runs.
class Bag
  include Enumerable
  def each; yield 2; yield 1; end
  private :sort, :map, :first, :to_a, :include?, :tally, :group_by, :reduce, :each_slice
  protected :max
  def own = sort
  def own_self = self.sort
  def top_of(o) = o.max
end
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
b = Bag.new
try { b.sort }
try { b.map { |x| x } }
try { b.map(&:to_s) }
try { b.first }
try { b.to_a }
try { b.include?(1) }
try { b.tally }
try { b.group_by { |x| x } }
try { b.reduce(:+) }
try { b.each_slice(1) { } }
try { b.max }
try { b.public_send(:sort) }
try { b.send(:sort) }
p b.own, b.own_self, b.top_of(Bag.new), b.min

class Sub < Bag
  public :sort
end
class Plain < Bag
end
p Sub.new.sort
try { Plain.new.sort }

# a word a later body gives
class Late
  include Enumerable
  def each = yield(3)
end
p Late.new.sort
class Late
  private :sort
end
begin
  p Late.new.sort
rescue NoMethodError => e
  puts e.message
end

class Ver
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  private :between?
end
x = Ver.new(1)
try { x.between?(x, x) }
p x > x
