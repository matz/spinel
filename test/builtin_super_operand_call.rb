# An argument of a `super` into String, Array or Hash is a call of its own: one
# on a value that can be a Set, or an object of the program's class, runs the
# method of that class.
class Joined < String
  def initialize(name, parts)
    super("#{name}(#{parts.join(' ')})")
    @parts = parts
  end
end

class Bare < String
  def initialize(parts)
    super(parts.join("-"))
  end
end

class Bag
  def initialize(*a) = @a = a
  def join(sep) = "bag#{sep}#{@a.size}"
  def size = 3
  def to_a = [7, 8]
end

class Sized < Array
  def initialize(of)
    super(of.size, 0)
  end
end

class Listed < Array
  def initialize(of)
    super(of.to_a)
  end
end

p Joined.new("a", %w[one two])
p Joined.new("b", Set.new([1, 2]))
p Bare.new(["b", "c"])
p Bare.new([1, nil, "x"])
p Bare.new(Set.new([1, 2]))
p Bare.new(Bag.new(1, 2))
p Sized.new([1, 2])
p Sized.new(Set.new([5]))
p Sized.new(Bag.new)
p Listed.new(Set.new([5, 6]))
p Listed.new(Bag.new)
p Listed.new(1..3)
