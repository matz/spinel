# spinel: share
# In a program that gives Object an `==`, a class below String, Array, Hash, an
# exception, Struct or Data has its core class's until it gets one of its own,
# and again once that is removed. Once it undefines `==`, it has none.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
def boxed(v) = [v, 5][0]

class Object
  def ==(o) = o.equal?(3)
end
class Word < String; end
class List < Array; end
class Table < Hash; end
class Oops < StandardError; end
class Row < Struct.new(:v); end
class Spot < Data.define(:v); end

def compared(time)
  { Word: Word.new("a"), List: List.new([1]), Table: Table.new, Oops: Oops.new("a"), Row: Row.new(1),
    Spot: Spot.new(v: 1) }.each do |name, v|
    tell("#{name} #{time}") { [boxed(v) == 3, boxed(v) != 3, boxed(v) == 5, boxed(v) == v.dup, [v].include?(3)] }
  end
end
def compared_known(time)
  tell("known Word #{time}") { [Word.new("a") == 3, Word.new("a") != 3, Word.new("a") == 5, Word.new("a") == Word.new("a")] }
  tell("known List #{time}") { [List.new([1]) == 3, List.new([1]) != 3, List.new([1]) == 5, List.new([1]) == List.new([1])] }
  tell("known Table #{time}") { [Table.new == 3, Table.new != 3, Table.new == 5, Table.new == Table.new] }
  tell("known Oops #{time}") { [Oops.new("a") == 3, Oops.new("a") != 3, Oops.new("a") == 5, Oops.new("a") == Oops.new("a")] }
  tell("known Row #{time}") { [Row.new(1) == 3, Row.new(1) != 3, Row.new(1) == 5, Row.new(1) == Row.new(1)] }
  tell("known Spot #{time}") { [Spot.new(v: 1) == 3, Spot.new(v: 1) != 3, Spot.new(v: 1) == 5, Spot.new(v: 1) == Spot.new(v: 1)] }
end
compared("first")
compared_known("first")
tell("Word here") { [Word.new("a") == 3, boxed(Word.new("a")) == 3, Word.new("a") != 3, 3 == Word.new("a")] }
tell("List here") { [List.new([1]) == 3, boxed(List.new([1])) == 3, List.new([1]) != 3, List.new([1]) == [1]] }
tell("Table here") { [Table.new == 3, boxed(Table.new) == 3, Table.new != 3, Table.new == {}] }
tell("Oops here") { [Oops.new("a") == 3, boxed(Oops.new("a")) == 3, Oops.new("a") != 3, Oops.new("a") == Oops.new("a")] }
tell("Row here") { [Row.new(1) == 3, boxed(Row.new(1)) == 3, Row.new(1) != 3, Row.new(1) == Row.new(1)] }
tell("Spot here") { [Spot.new(v: 1) == 3, boxed(Spot.new(v: 1)) == 3, Spot.new(v: 1) != 3, Spot.new(v: 1) == Spot.new(v: 1)] }

class Word
  def ==(o) = o.equal?(5)
end
class List
  def ==(o) = o.equal?(5)
end
class Table
  def ==(o) = o.equal?(5)
end
class Oops
  def ==(o) = o.equal?(5)
end
class Row
  def ==(o) = o.equal?(5)
end
class Spot
  def ==(o) = o.equal?(5)
end
compared("with its own")
tell("Word here") { [Word.new("a") == 5, boxed(Word.new("a")) == 5, Word.new("a") == 3] }
tell("Oops here") { [Oops.new("a") == 5, boxed(Oops.new("a")) == 5, Oops.new("a") == 3] }
tell("Row here") { [Row.new(1) == 5, boxed(Row.new(1)) == 5, Row.new(1) == 3] }

class Word
  remove_method :==
end
class List
  remove_method :==
end
class Table
  remove_method :==
end
class Oops
  undef ==
end
class Row
  remove_method :==
end
class Spot
  undef ==
end
compared("at last")
tell("Word here") { [Word.new("a") == 5, boxed(Word.new("a")) == 3, Word.new("a") == Word.new("a")] }
tell("Oops here") { boxed(Oops.new("a")) == 3 }
tell("Row here") { [Row.new(1) == 5, boxed(Row.new(1)) == 3, Row.new(1) == Row.new(1)] }

# A def and its undef in one body.
class Brief < StandardError
  def ==(o) = o.equal?(3)
  undef ==
end
class BriefRow < Struct.new(:v)
  def ==(o) = o.equal?(3)
  remove_method :==
end
tell("Brief") { boxed(Brief.new("a")) == 3 }
tell("BriefRow") { [boxed(BriefRow.new(1)) == 3, boxed(BriefRow.new(1)) == BriefRow.new(1)] }
