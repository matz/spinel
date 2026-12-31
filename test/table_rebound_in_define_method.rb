# A define_method block shares its definer's locals: what it stores there is
# evidence about the Array the local holds.
class Item
  attr_reader :n
  def initialize(n) = @n = n
end

class Tables
  def self.rebound
    rows = [[1, 2], [3, 4]]
    define_method(:rebind) { rows = [[1.5]] }
    new.rebind
    rows
  end

  def self.pushed
    rows = [[1, 2]]
    define_method(:push_float) { rows << [2.5] }
    new.push_float
    rows
  end

  def self.stored
    rows = [[1.5], [2.5]]
    define_method(:store) { rows[0] = ["s"] }
    new.store
    rows
  end

  def self.same_kind
    rows = [[1, 2]]
    define_method(:more) { rows << [3, 4] }
    define_method(:total) { rows.sum { |a, b| a * b } }
    new.more
    p new.total
    rows
  end

  def self.objects
    items = [Item.new(1), Item.new(2)]
    define_method(:swap) { items = [3, "four"] }
    p items.map(&:n)
    new.swap
    items
  end

  def self.destructured
    rows = [[1, 2]]
    define_method(:take) { rows, _ = [[0.5]], 1 }
    new.take
    rows
  end
end
p Tables.rebound
p Tables.pushed
p Tables.stored
p Tables.same_kind
p Tables.objects
p Tables.destructured
