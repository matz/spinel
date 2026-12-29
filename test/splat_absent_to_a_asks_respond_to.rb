# A #to_a or #to_ary that is taken away: an undef leaves no method, not
# Enumerable's or Hash's below it, and the class's own respond_to? is asked
# before method_missing, as CRuby's conversions ask it.
def spread(x) = [*x]
def add(x)
  [0] + x
rescue TypeError => e
  e.class
end

class Bag
  include Enumerable
  def each = yield(1)
  def inspect = "bag"
end
bag = Bag.new
p spread(bag)
class Bag
  def to_a = [7]
end
p spread(bag)
class Bag
  undef_method :to_a
end
p spread(bag)
class Bag
  def to_a = [8]
end
p spread(bag)
class Bag
  remove_method :to_a
end
p spread(bag)

class Dict < Hash
  def to_a = [9]
  def method_missing(name, *) = name == :to_a ? [:dict] : super
end
dict = Dict.new
dict[1] = 2
p spread(dict)
class Dict
  undef_method :to_a
end
p spread(dict)

# respond_to? says no, by itself, through super, or with one parameter
class No
  def to_a = [1]
  def to_ary = [2]
  def respond_to?(name, all = false) = name.start_with?("to_a") ? false : super
  def method_missing(name, *) = name.start_with?("to_a") ? [:asked] : super
  def inspect = "no"
end
class Above
  def to_a = [3]
  def respond_to?(name, all = false) = super
  def method_missing(name, *) = name == :to_a ? [:asked] : super
  def inspect = "above"
end
class One
  def to_a = [4]
  def respond_to?(name) = name != :to_a
  def method_missing(name, *) = name == :to_a ? [:asked] : super
  def inspect = "one"
end
no, above, one = No.new, Above.new, One.new
p spread(above)
class No
  remove_method :to_a
  remove_method :to_ary
end
class Above
  remove_method :to_a
end
class One
  remove_method :to_a
end
p spread(no), add(no), spread(above), spread(one)

# ...and where it says yes, method_missing answers, or its NoMethodError goes on
class Yes
  def to_a = [5]
  def respond_to?(name, all = false) = name == :to_a || super
  def method_missing(name, *) = name == :to_a ? [:yes, respond_to?(:to_a)] : super
end
class Raises
  def to_a = [6]
  def respond_to?(name, all = false) = true
  def method_missing(name, *) = super
end
yes, raises = Yes.new, Raises.new
p spread(yes)
class Yes
  remove_method :to_a
end
class Raises
  remove_method :to_a
end
p spread(yes)
begin
  p spread(raises)
rescue NoMethodError => e
  p e.class
end
