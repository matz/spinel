# A `new` of the program that gives nil or an object of another class, made
# after a call of it has run: the result's own method runs, NilClass's for nil.
class NilClass
  def e = :nil_e
end
class Integer
  def e = :int_e
end
class Other
  def initialize = @o = 5
  def e = @o
end
class Shape
  def initialize = @v = "x"
  def e = @v.upcase
end

class ToNil < Shape
  def self.bare = new.e
  def self.by_self = self.new.e
  def self.make = new
  def self.held
    x = new
    x.e
  end
  def again = self.class.new.e
end
def to_nil = [ToNil.bare, ToNil.by_self, ToNil.make.e, ToNil.held, ToNil.new.e]
KEPT = ToNil.new
p to_nil, KEPT.again
class ToNil
  def self.new = nil
end
p to_nil, KEPT.again

class ToOther < Shape
  def self.bare = new.e
  def again = self.class.new.e
end
OTHER = ToOther.new
p ToOther.bare, OTHER.again
class ToOther
  def self.new = Other.new
end
p ToOther.bare, OTHER.again

# nil on some runs only: by a return ahead of super, or beside an Integer.
class Limited < Shape
  @made = 0
  def self.bare = new.e
  def again = self.class.new.e
end
LIMITED = Limited.new
p Limited.bare, LIMITED.again
class Limited
  def self.new
    return nil if (@made += 1) > 2
    super
  end
end
p Limited.bare, LIMITED.again, Limited.bare, LIMITED.again

class Mixed < Shape
  @made = 0
  def self.bare = new.e
end
p Mixed.bare
class Mixed
  def self.new = (@made += 1) > 1 ? nil : 3
end
p Mixed.bare, Mixed.bare

# A class method with arguments that gives an instance or nil.
class Found < Shape
  def self.find(b)
    return nil unless b
    new
  end
end
p Found.find(true).e, Found.find(false).e

# A `new` from a module that the class extends ahead of the call.
module Makes
  def new = Other.new
end
class Extended < Shape
  def once_more = self.class.new.e
end
EXTENDED = Extended.new
Extended.extend(Makes)
p EXTENDED.once_more

# self.class in a class method is Class, whose `new` makes a class.
class ClassSide
  def self.make = self.class.new
end
p ClassSide.make.nil?
class ClassSide
  def self.new = :s
end
p ClassSide.make.nil?, ClassSide.new
