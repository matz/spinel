# spinel: share
# A program that gives an `==` to Object and to a core class: a class below the
# core one is compared by the core class's new `==`, once its def has run.

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
def boxed(v) = [v, 5][0]

class Object
  def ==(o) = o.equal?(6)
end
class List < Array; end
class Table < Hash; end
class Oops < StandardError; end

class Array
  def ==(o) = o.equal?(4)
end
class Hash
  prepend(Module.new do
    def ==(o) = o.equal?(4)
  end)
end
class Exception
  def ==(o) = o.equal?(4)
end
tell("List") { [boxed(List.new([1])) == 4, List.new([1]) == 4, boxed(List.new([1])) == 6, List.new([1]) != 4] }
tell("Table") { [boxed(Table.new) == 4, Table.new == 4, boxed(Table.new) == 6, Table.new != 4] }
tell("Oops") { [boxed(Oops.new("a")) == 4, Oops.new("a") == 4, boxed(Oops.new("a")) == 6, Oops.new("a") != 4] }

class List
  def ==(o) = o.equal?(5)
end
class Table
  def ==(o) = o.equal?(5)
end
class Oops
  def ==(o) = o.equal?(5)
end
def later
  tell("List") { [boxed(List.new([1])) == 5, boxed(List.new([1])) == 4, List.new([1]) == 5, List.new([1]) != 5] }
  tell("Table") { [boxed(Table.new) == 5, boxed(Table.new) == 4, Table.new == 5, Table.new != 5] }
  tell("Oops") { [boxed(Oops.new("a")) == 5, boxed(Oops.new("a")) == 4, Oops.new("a") == 5, Oops.new("a") != 5] }
end
later
