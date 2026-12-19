Row = Struct.new(:value)
class << Row
  private :[]
  alias saved []
end

# The same call must see each interval, even when the last one is public.
def direct
  p Row.saved(1)
rescue NoMethodError => e
  p [e.name, e.message.include?("private")]
end
direct
p Row.send(:saved, 2)
class << Row
  public :saved
  alias_method :saved, :[]
end
direct
class << Row
  private :saved
  alias saved []
end
direct
class << Row
  public :saved
  alias saved []
  def [](n) = n + 10
end
direct
p Row[3]

Entry = Data.define(:value)
class << Entry
  def method_missing(name, *args) = [name, args]
  alias saved []
  protected :saved
  alias saved []
end
def build(k)
  p k.public_send(:saved, 4)
  p k.send(:saved, 5)
end
build(Entry)
class << Entry
  public "saved"
  alias_method :saved, :[]
end
build(Entry)

Point = Struct.new(:x)
class << Point
  protected :[]
  alias saved []
end
class Child < Point
  def self.read = Point.saved(6)
end
p Child.read
class Point
  owner = begin
    send(:public_class_method, :saved)
  end
  p owner
end
p Point.saved(7)
