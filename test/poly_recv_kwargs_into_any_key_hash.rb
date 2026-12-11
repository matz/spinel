# spinel: needs-rbs-parser
# A braceless keyword hash into a parameter held as a Hash with keys of any class, on a receiver only
# known at run time: the method's arm was dropped from the dispatch, and the call answered NoMethodError.
# (The signature is what types the parameter so: an Integer-keyed Hash of any value is that kind.)
class Table
  # @rbs (Hash[Integer, untyped]) -> Integer
  def update(values)
    values.each { |name, value| puts "#{name.inspect} #{value.inspect}" }
    values[0] = :added
    values.size
  end

  # @rbs (Integer, Hash[Integer, untyped]) -> String
  def insert(at, values) = "#{at} #{values.inspect}"
end

class Archive
  def update(text) = "archive #{text}"
  def insert(at, text) = "archive #{at} #{text}"
end

def pick(i) = [Table.new, Archive.new, nil][i]

p pick(0).update(stock: 2, "name": "board", sizes: [1, 2])
p pick(1).update("x")
puts pick(0).insert(3, stock: 2)
puts pick(1).insert(4, "y")

given = { stock: 5 }
p pick(0).update(**given, qty: nil)
p given
