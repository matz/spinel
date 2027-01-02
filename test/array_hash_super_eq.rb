# spinel: share
# `super` in an Array or Hash class's own `==` is Array#== or Hash#==: it does
# not ask that `==` again, whatever the operand is held as.

class List < Array
  def ==(o) = super
end
class OrNil < Array
  def ==(o) = o.nil? || super
end
class Under < OrNil
end
class Table < Hash
  def ==(o) = super(o)
end
class TableOr < Hash
  def ==(o) = o == :any || super
end
# An object that converts to an Array, whose own `==` is then asked.
class Conv
  def to_ary = [1]
  def ==(o) = "asked"
end

one = List.new([1])
p one == List.new([1]), one == List.new([2]), one == [1], one == nil
all = [one, List.new([1, 2]), OrNil.new([1]), Under.new([nil]), [1], [1.0], [nil], [], nil, 1, :a, "a", { 1 => 2 }, Conv.new]
p all.map { |o| one == o }, all.map { |o| one != o }
p all.map { |o| OrNil.new([1]) == o }, all.map { |o| Under.new([nil]) == o }, all.map { |o| List.new == o }
p all.map { |r| r == List.new([1]) }

table = Table.new
table[:a] = 1
same = Table.new
same[:a] = 1.0
any = TableOr.new
any[:a] = 1
tables = [table, same, any, Table.new, { a: 1 }, { a: 2 }, { "a" => 1 }, {}, nil, 1, [[:a, 1]], :any]
p tables.map { |o| table == o }, tables.map { |o| table != o }
p tables.map { |o| any == o }, tables.map { |r| r == table }

# The elements are compared by their own `==`, and one that holds itself ends.
class Any
  def ==(o) = true
end
p [List.new([one]), List.new([List.new([2])]), [[1]], [1]].map { |o| List.new([one]) == o }
p [List.new([3]), List.new([3, 4]), nil].map { |o| List.new([Any.new]) == o }
loop1 = List.new([1])
loop1 << loop1
loop2 = List.new([1])
loop2 << loop2
p [loop1, List.new([1, 2]), 1].map { |o| loop1 == o }
