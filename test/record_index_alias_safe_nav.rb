Row = Struct.new(:x)
class << Row
  alias saved []
  def [](n) = saved(n + 1)
  def nil? = true
end
Entry = Data.define(:x)
class << Entry
  alias_method :saved, :[]
  def new(n) = :custom
end

def read(klass) = klass&.saved(2).x
p read(Row)
p read(Entry)
begin
  read(nil)
rescue NoMethodError => e
  p [e.name, e.receiver]
end

def receiver(klass)
  puts :receiver
  klass
end
def argument
  puts :argument
  3
end
def build(klass) = receiver(klass)&.saved(argument)&.x
p build(nil)
p build(Row)
p build(Entry)
