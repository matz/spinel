Record = Struct.new(:value)
def read_value
  Record.build(3).value
end

begin
  p read_value
rescue NoMethodError
  p :missing
end

class << Record
  alias build []
end
p read_value

Skipped = Struct.new(:value)
0.times do
  class << Skipped
    alias skipped []
  end
end
begin
  p Skipped.skipped(1).value
rescue NoMethodError
  p :missing
end

class Builder
  def build(n)
    yield n
  end
end
builder = Builder.new
p builder.build(3) { |n| n + 1 }

# Different classes can reach the same call site.
First = Struct.new(:value)
class << First
  alias create []
  def [](n) = new(n)
end
class Second
  def self.create(n) = First.new(n + 1)
end
def via_class(klass)
  klass.create(6).value
end
p via_class(First)
p via_class(Second)

Rebound = Struct.new(:value)
class << Rebound
  alias make []
  def [](n) = n + 2
  alias make []
end
p Rebound.make(3)

Hidden = Struct.new(:value)
class << Hidden
  alias make []
  private :make
end
begin
  p Hidden.make(3)
rescue NoMethodError
  p :private
end

PrivateSource = Struct.new(:value)
class << PrivateSource
  private :[]
  alias make []
  def [](n) = n + 1
end
begin
  p PrivateSource.make(3)
rescue NoMethodError
  p :private
end

module Front
  def make(n) = n + 1
end
Shadowed = Struct.new(:value)
class << Shadowed
  alias make []
  def [](n) = n + 2
  prepend Front
end
p Shadowed.make(3)
