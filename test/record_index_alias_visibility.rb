Row = Struct.new(:value)
def build(klass) = klass.saved(4)

name = begin
  def Row.saved(n) = :before
end
p name
p Row.saved(*[3])
p build(Row)
class << Row
  alias saved []
end
p Row.saved(3)
p build(Row)
class << Row
  private :[]
  alias saved []
  alias hidden []
end
p build(Row)
begin
  p Row[4]
rescue NoMethodError => e
  p e.name
end
begin
  p Row.hidden(4)
rescue NoMethodError => e
  p e.name
end

Entry = Data.define(:value)
deferred = ->(k) { k.saved(6) }
def Entry.method_missing(name, *args) = [name, args]
p Entry.saved(*[5, 6])
class << Entry
  private
  def saved(n) = n + 2
end
p Entry.saved(5)
p Entry.send(:saved, 5)
require_relative 'fixtures/record_index_first_alias'
p deferred.call(Entry)
p Entry.saved(5)
class << Entry
  protected :[]
  alias saved []
  alias_method :saved, :[]
  def [](n) = :custom
end
p build(Entry)
p Entry.saved(5)

# A different implementation does replace the alias.
Changed = Struct.new(:value)
class << Changed
  alias saved []
  def [](n) = n + 1
  alias saved []
end
p build(Changed)
