# A class macro whose calls are all expanded was refused for its own body's
# define_method when a block that calls a method of the same name was copied.
# `@items.map { }` is split where @items may be an Enumerable of the program's,
# and the copy's `c.column`, an Order's reader, had no class facts: it counted
# as a call of the name, so `t.column` on an unknown value counted for the macro.
class Model
  def self.column(name, type, null: true)
    define_method(name) { @v }
  end
  def initialize(v) = @v = v
end
class Item < Model
  column :id, :integer
end
class Table
  def column(name, type, null: true) = p([name, type, null])
end
class Order
  attr_reader :column
  def initialize(column) = @column = column
end
class Rows
  include Enumerable
  def initialize(rows) = @rows = rows
  def each(&block)
    @rows.each(&block)
    self
  end
end
class Query
  def initialize(items) = @items = items
  def specs
    @items.map do |c|
      if c.is_a?(Order)
        "by #{c.column}"
      else
        c.to_s
      end
    end
  end
end
KEEP = []
def keep(&block) = KEEP << block
def with(&block) = block
p Item.new(3).id
with { |t| t.column :data, :blob, null: false }.call(Table.new)
keep { |items| p Query.new(items).specs }
KEEP.each do |k|
  k.call([Order.new(:a), :b])
  k.call(Rows.new([Order.new(:c), "d"]))
end
