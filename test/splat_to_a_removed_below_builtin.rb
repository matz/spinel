# A splat of an object whose class stands on a builtin and has lost its own to_a: the builtin's to_a answers where it
# has one, Enumerable's walks #each, and a builtin with none leaves the object itself, or its method_missing's answer.

def spread(x)
  r = [*x]
  r.map { |e| Integer === e ? e : :other }
end

class Oops < StandardError
  def each
    yield 2
  end
  def to_a = [9]
end
x = Oops.new("m")
p [*x]
class Oops
  remove_method :to_a
end
r = [*x]
p r.length
p r[0].equal?(x)

class Amount < Numeric
  def each
    yield 2
  end
  def to_a = [9]
end
x = Amount.new
p spread(x)
class Amount
  remove_method :to_a
end
p spread(x)

class Moment < Time
  def each
    yield 2
  end
  def to_a = [9]
end
x = Moment.at(0)
p spread(x)
class Moment
  remove_method :to_a
end
p spread(x).length

# (with a method_missing: asked where no to_a is left)
class KeyError
  def zz = 1
end
class Lost < KeyError
  def each
    yield 2
  end
  def to_a = [9]
  def method_missing(name, *args) = name == :to_a ? [41] : super
end
x = Lost.new("m")
p spread(x)
class Lost
  remove_method :to_a
end
p spread(x)

class Unit < Numeric
  def to_a = [9]
  def method_missing(name, *args) = name == :to_a ? [41] : super
end
x = Unit.new
p spread(x)
class Unit
  undef_method :to_a
end
p spread(x)

class Clock < Time
  def to_a = [9]
  def method_missing(name, *args) = name == :to_a ? [41] : super
end
x = Clock.at(0)
p spread(x)
class Clock
  undef_method :to_a
end
p spread(x)
