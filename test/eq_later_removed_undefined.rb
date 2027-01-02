# spinel: share
# A class that gets, removes or undefines its `==` later is compared by the one
# it has when the call runs, below a core class too.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
def boxed(v) = [v, 5][0]

class List < Array; end
class Text < String; end
class Keys < Hash; end
class Row < Struct.new(:v); end
class Oops < StandardError; end
class Plain; end
OOPS = Oops.new("a")
def later
  tell("List") { [boxed(List.new) == [], boxed(List.new) == 3, boxed(List.new) != 3] }
  tell("Text") { [boxed(Text.new("a")) == "a", boxed(Text.new("a")) == 3] }
  tell("Keys") { [boxed(Keys.new) == {}, boxed(Keys.new) == 3] }
  tell("Row") { [boxed(Row.new(1)) == Row.new(1), boxed(Row.new(1)) == 3] }
  tell("Oops") { [boxed(OOPS) == OOPS, boxed(OOPS) == 3] }
  tell("Plain") { [boxed(Plain.new) == Plain.new, boxed(Plain.new) == 3] }
end
later
class List
  def ==(o) = o == 3
end
class Text
  def ==(o) = o == 3
end
class Keys
  def ==(o) = o == 3
end
class Row
  def ==(o) = o == 3
end
class Oops
  def ==(o) = o == 3
end
class Plain
  def ==(o) = o == 3
end
later

class RemovesList < Array
  def ==(o) = o == 3
end
class RemovesKeys < Hash
  def ==(o) = o == 3
end
def removed
  tell("RemovesList") { [boxed(RemovesList.new) == [], boxed(RemovesList.new) == 3, [boxed(RemovesList.new)] == [[]]] }
  tell("RemovesKeys") { [boxed(RemovesKeys.new) == {}, boxed(RemovesKeys.new) == 3, [boxed(RemovesKeys.new)] == [{}]] }
end
removed
class RemovesList
  remove_method :==
end
class RemovesKeys
  remove_method :==
end
removed

class Undefines
  def ==(o) = o == 3
end
class UndefinesRow < Struct.new(:v)
  def ==(o) = o == 3
end
class UndefinesOops < StandardError
  def ==(o) = o == 3
end
def undefined
  [Undefines.new, UndefinesRow.new(1), UndefinesOops.new("a")].each do |v|
    tell(v.class) { boxed(v) == 3 }
    tell(v.class) { boxed(v) != 3 }
    tell(v.class) { [boxed(v)] == [3] }
  end
end
undefined
class Undefines
  undef_method :==
end
class UndefinesRow
  undef_method :==
end
class UndefinesOops
  undef_method :==
end
undefined
