# a boxed Struct runs Struct's and Enumerable's block walks where a program class has the same name
class Tool
  def select = :tool
  def filter = :tool
  def map = :tool
  def collect = :tool
  def find_all = :tool
  def reject = :tool
  def sort_by = :tool
end
Point = Struct.new(:x, :y)
items = [Tool.new, Point.new(1, 2), [3, 0]]

items.each { |o| p o.select { |v| v > 1 } }
items.each { |o| p o.filter { |v| v > 1 } }
items.each { |o| p o.map { |v| v * 2 } }
items.each { |o| p o.collect { |v| -v } }
items.each { |o| p o.find_all { |v| v > 1 } }
items.each { |o| p o.reject { |v| v > 1 } }
items.each { |o| p o.sort_by { |v| -v } }

# a Struct with its own method of the name keeps it
Own = Struct.new(:x) do
  def map = :own
end
[Tool.new, Own.new(1)].each { |o| p o.map { |v| v } }

# select and filter are Struct's own, whatever each it has
Twice = Struct.new(:x) do
  def each
    yield x
    yield x
  end
end
[Tool.new, Twice.new(5)].each { |o| p o.select { |v| v } }

# a value with none of the names still raises
begin
  [Tool.new, Object.new].each { |o| o.map { |v| v } }
rescue NoMethodError => e
  p e.message.start_with?("undefined method 'map'")
end

# where only a Struct defines the name, another Struct still walks its members
Named = Struct.new(:x) do
  def sort_by = :named
end
Plain = Struct.new(:a, :b)
[Named.new(1), Plain.new(2, 1)].each { |o| p o.sort_by { |v| v } }

# a Struct that undefines the name, hides it, or has no `each` to walk with
# raises as before
class Undefined < Struct.new(:x, :y)
  undef_method :map
  undef_method :collect
end
class Hidden < Struct.new(:x, :y); private :select; end
class Eachless < Struct.new(:x, :y); undef_method :each; end
[Undefined.new(1, 2), Hidden.new(1, 2), Eachless.new(1, 2)].each do |o|
  begin; p o.map { |v| v > 1 }; rescue NoMethodError => e; p e.class; end
  begin; p o.collect { |v| v > 1 }; rescue NoMethodError => e; p e.class; end
  begin; p o.select { |v| v > 1 }; rescue NoMethodError => e; p e.class; end
end

# each member is read at its turn; select and filter keep it as the block left it
Live = Struct.new(:x, :y)
def live(n) = [Live.new("a#{n}", "b#{n}"), Tool.new].first
s = live(1); p s.map { |v| s.y = "set"; v }
s = live(2); p s.collect { |v| s.y = "set"; v }
s = live(3); p s.select { |v| s.x = "set"; true }
s = live(4); p s.filter { |v| s.y = "set"; true }
s = live(5); p s.find_all { |v| s.x = "set"; true }
s = live(6); p s.reject { |v| s.y = "set"; false }
s = live(7); p s.sort_by { |v| s.y = "0"; v }
# the member a block has replaced stays alive until the walk has kept it
s = live(8); p s.find_all { |v| s.x = "gone"; s.y = "gone"; 200.times { "z" * 64 }; true }
