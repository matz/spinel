# spinel: share
# `private :==` in a class below a core class closes the `==` it inherits, and a
# call is refused, also before the class gets a private one of its own.

class Text < String; end
class List < Array; end
class Table < Hash; end
class Fault < StandardError; end
class Row < Struct.new(:v); end

def tell(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
def compared(time)
  text = Text.new("a")
  list = List.new([1])
  table = Table.new
  fault = Fault.new("a")
  row = Row.new(1)
  tell("Text #{time}") { text == "a" }
  tell("List #{time}") { list == [1] }
  tell("Table #{time}") { table == {} }
  tell("Fault #{time}") { fault == fault }
  tell("Row #{time}") { row == row }
end

class Text
  private :==
end
class List
  private :==
end
class Table
  private :==
end
class Fault
  private :==
end
class Row
  private :==
end
compared("closed")

class Text
  private def ==(o) = o == 3
end
class List
  private def ==(o) = o == 3
end
class Table
  private def ==(o) = o == 3
end
class Fault
  private def ==(o) = o == 3
end
class Row
  private def ==(o) = o == 3
end
compared("with its own")

class Object
  def ==(o) = o.equal?(3)
end
compared("beside Object's")
