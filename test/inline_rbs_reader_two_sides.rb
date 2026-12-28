# An annotated reader of a container (`@d ||= []`) speaks for its own side's variable: the class object's and an
# instance's of one name are two variables, each keeping what is written to it
class Decl
  # @rbs @d: bool

  def initialize = @d = false
  def d = @d
  #: () -> Array[Integer]
  def self.d
    @d ||= [1]
  end
end
Decl.d << 2
p Decl.d, Decl.new.d, Decl.d.sum

class Plain
  def initialize = @d = 3
  def dd = @d
end
class Below < Plain
  #: () -> Array[Integer]
  def self.d
    @d ||= []
  end
end
Below.d << 4
p Below.d, Below.new.dd, Below.d.max

class Both
  #: () -> Hash[String, Integer]
  def d
    @d ||= {"a" => 1}
  end
  #: () -> Array[Integer]
  def self.d
    @d ||= [1]
  end
end
b = Both.new
b.d["b"] = 2
Both.d << 5
p Both.d, b.d, b.d.sum { |_k, v| v }

class Same
  #: () -> Array[Integer]
  def d
    @d ||= []
  end
  #: () -> Array[Integer]
  def self.d
    @d ||= []
  end
end
s = Same.new
s.d << 7
Same.d << 8
p s.d, Same.d, s.d.sum + Same.d.sum

class Attr
  attr_accessor :d
  #: () -> Array[Integer]
  def self.d
    @d ||= []
  end
end
a = Attr.new
a.d = "x"
Attr.d << 9
p a.d, Attr.d, Attr.new.d
