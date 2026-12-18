class List < Array
end

class Table < Hash
end

class Closed < Array
  class << self
    undef new
  end
end

class Named
  def initialize(name:)
    @name = name
  end
  attr_reader :name
end

def with_default(k, ...)
  k.new(3, ...)
end

def build(k, ...)
  k.new(...)
end

list = with_default(List)
p list.class, list.length, list[0]
table = with_default(Table)
p table.class, table.default, table[:absent]
p build(List, 4) { |i| i * 2 }[3]
table = build(Table) { |h, k| h[k] = k * 2 }
p table[5], table.length
p build(Named, name: "ok").name

class Mixed < Array
  def add_number
    self << 5
  end
end
Mixed.new.add_number
p build(Mixed, 2, "a")

begin
  build(Closed, **{})
rescue NoMethodError => e
  p e.name, e.message
end
