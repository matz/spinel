Row = Struct.new(:x)
def build
  Row.send(:saved, 3).x
end
begin
  p build
rescue NoMethodError
  p :missing
end

class << Row
  alias saved []
  def [](n) = saved(n + 1)
  def new(n) = :custom
  def via_self(n) = send(:saved, n)
end
klass = Row
p klass.send(:saved, 4).x
p build
p Row.via_self(5).x
p Row.__send__("saved", 6).x

Entry = Data.define(:x)
def Entry.method_missing(name, *args) = [name, args]
def Entry.wrap = send(:saved, 2)
p Entry.wrap
class << Entry
  alias_method :saved, :[]
end
class Entry
  def initialize(x:) = super(x: x * 2)
end
p Entry.wrap.x
data = Entry
p data.send(:saved, 4).x
p Entry.public_send(:saved, 5).x
