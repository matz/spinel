# A class that has a #to_a or #to_ary for a part of the run alone: where the
# def has not run yet, or is taken away, a splat and an Array operand ask
# what a class without one is asked, Enumerable's #to_a or method_missing.
def show(x)
  p [*x], [0] + x
rescue TypeError, ArgumentError, NoMethodError => e
  p e.class
end

class Lost
  def to_a = [1, 2]
  def to_ary = [3, 4]
  def method_missing(name, *args, &block) = name.start_with?("to_a") ? [name] : super
  def respond_to_missing?(name, all = false) = name.start_with?("to_a") || super
end
lost = Lost.new
show(lost)
show([5])
class Lost
  remove_method :to_a
  remove_method :to_ary
end
show(lost)
show([5])

class Late
  def method_missing(name, ...) = name == :to_a ? [:late] : super
  def inspect = "late"
end
def spread(x) = [*x]
late = Late.new
p spread(late), spread(3)
class Late
  def to_a = [6]
end
p spread(late), spread(nil)

# an undef in a subclass leaves the superclass's
class Above
  def to_a = [7]
  def method_missing(name, *) = name == :to_a ? [:above] : super
end
class Below < Above; end
p spread(Below.new), spread(Above.new)
class Below
  undef_method :to_a
end
p spread(Below.new), spread(Above.new)

# respond_to_missing? answers no: no conversion, and method_missing is not called
class Quiet
  def to_a = [8]
  def method_missing(name, *) = raise("asked")
  def respond_to_missing?(name, all = false) = false
  def inspect = "quiet"
end
p spread(Quiet.new)
class Quiet
  remove_method :to_a
end
p spread(Quiet.new)

# a NoMethodError out of method_missing is no conversion where there is no respond_to_missing?, and goes on where it said yes
class Plain
  def to_a = [9]
  def method_missing(name, *) = super
  def inspect = "plain"
end
class Sure
  def to_a = [10]
  def method_missing(name, *) = super
  def respond_to_missing?(name, all = false) = true
end
p spread(Plain.new), spread(Sure.new)
class Plain
  remove_method :to_a
end
class Sure
  remove_method :to_a
end
p spread(Plain.new)
begin
  p spread(Sure.new)
rescue NoMethodError => e
  p e.class
end

# Enumerable's and Hash's own come before method_missing
class Pair
  include Enumerable
  def each
    yield 11
    yield 12
  end
  def to_a = [13]
  def method_missing(name, *) = [:pair]
end
class Dict < Hash
  def to_a = [14]
  def method_missing(name, *) = [:dict]
end
dict = Dict.new
dict[:k] = 15
p spread(Pair.new), spread(dict)
class Pair
  remove_method :to_a
end
class Dict
  remove_method :to_a
end
p spread(Pair.new), spread(dict)
