# String#== with an operand that is no String asks whether the operand
# has #to_str, and then answers operand == string (without calling to_str).

class Name
  def initialize(name)
    @name = name
  end

  def ==(other) = @name == other
  def to_str = @name
end

class Loud
  def to_str = raise("to_str is not called")
  def ==(other) = other == "yes"
end

class NoEq
  def to_str = "x"
end

class NoConv
  def ==(other) = true
end

class Nilly
  def to_str = "n"
  def ==(other) = nil
end

# a class no call compares with a String itself, and its subclass
class Tag
  def initialize(name) = @name = name
  def ==(other) = @name == other
  def to_str = @name
end

class Badge < Tag
end

class SubName < Name
end

a = Name.new("Post")
p a == "Post"
p "Post" == a
p "Comment" == a
p "Post" != a
p a == Name.new("Post")
p "yes" == Loud.new
p "no" == Loud.new
p "x" == NoEq.new
p "x" == NoConv.new
p "n" == Nilly.new
p "Post".eql?(a)
p "Post" === a

vals = ["Post", a, 1]
p vals.map { |v| "Post" == v }
p [Name.new("Post"), "Post"].map { |v| v == "Post" }
boxed = [a, "Post"].first
p "Post" == boxed

p "x" == Tag.new("x")
p Tag.new("x") == Tag.new("x")
p "y" == Badge.new("y")
p "z" == Badge.new("y")
p "Post" == SubName.new("Post")

# an object Array read past its end is nil: no == is called
class Held
  def initialize(name) = @name = name
  def ==(other) = @name == other
  def to_str = @name
end

held = [Held.new("a")]
p "a" == held[0]
p "a" == held[5]
p "a" != held[5]

# a #to_str that yields still counts, though the comparison calls none
class Yielder
  def to_str = yield
  def ==(other) = true
end

p "x" == [Yielder.new, 0][0]

# eql? and uniq stay strict
p "s".eql?([Held.new("s"), 1][0])
p ["s", Held.new("s")].uniq.size

# a boxed operand whose == also takes an object of its class
class Key
  def initialize(name) = @name = name
  def ==(other) = other.is_a?(Key) ? true : @name == other
  def to_str = @name
end

key = Key.new("s")
p key == key
p "s" == [key, 0][0]
p "t" == [key, 0][0]

# an optional parameter ahead of the operand's
class Optional
  def ==(prefix = 0, other) = other == "o"
  def to_str = "o"
end

p "o" == Optional.new
p "z" == Optional.new

# an == answering an Integer or nil
class Maybe
  def ==(other) = (other == "x" ? 1 : nil)
  def to_str = "x"
end

p "x" == Maybe.new
p "y" == Maybe.new
