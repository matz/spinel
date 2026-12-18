Rows = Array
module Tables
  Grid = Rows
  Index = Hash
  Hidden = Hash
  private_constant :Hidden
end
Lookup = Tables::Index

def values(*xs)
  p :spread
  xs
end

def mapper
  p :block
  proc { |i| i * 2 }
end

p Rows.new(3) { |i| i + 1 }
p Tables::Grid.new(2) { |i, other| [i, other] }
p Rows.new(*values(3), &mapper)
p Tables::Grid.new(*values(2, 4))
p Lookup.new(*values(7)).default
p Tables::Index.new(*values(4), capacity: 2)[:missing]
p Lookup.new(*values) { |_, k| k }[:missing]
begin
  Lookup.new(*values(1, 2))
rescue ArgumentError => error
  p error.message
end

begin
  Tables::Hidden.new(*values(3, 4), capacity: 1)
rescue NameError => error
  p error.class
end

class Factory
  def self.new(*args)
    yield args
  end
end
Other = Factory
p Other.new(*values(1, 2, 3)) { |xs| xs.length }
