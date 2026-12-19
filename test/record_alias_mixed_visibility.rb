Row = Struct.new(:value)
class << Row
  alias saved []
end

# The same call site runs under each visibility. Its argument runs once.
def read
  p Row.saved(p(1))
rescue NoMethodError => e
  p [e.name, e.message.include?("private"), e.message.include?("protected")]
end

class Child < Row
  def self.read
    p Row.saved(2)
  rescue NoMethodError => e
    p [e.name, e.message.include?("private")]
  end
end

read
class << Row
  private :saved
  alias saved []
end
read
Child.read
class << Row
  protected "saved"
  alias_method :saved, :[]
end
read
Child.read
class << Row
  public :saved
end
read

Entry = Data.define(:value)
class << Entry
  protected :[]
  alias make []
  def method_missing(name, *args) = [name, args]
end

def build(k)
  p k.public_send(:make, 3)
  p k.send(:make, 4)
end
build(Entry)
class << Entry
  private :make
  alias make []
end
build(Entry)
class << Entry
  public :make
end
build(Entry)
