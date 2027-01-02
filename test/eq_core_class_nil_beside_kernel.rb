# spinel: share
# nil in a variable of a class below a core class answers by the `==` the program
# gives Kernel, also where the class gets its own `==` later, and with a value of
# any type. An object of the class is answered by the core class's until then.

module Kernel
  def ==(o) = o == 2 ? 7 : "none"
end
class Text < String; end
class List < Array; end
class Table < Hash; end
class Fault < StandardError; end
class Row < Struct.new(:v); end

def tell(name)
  puts "#{name}: #{yield.inspect}"
end
def compared(time, made)
  text = made ? Text.new("a") : nil
  list = made ? List.new([1]) : nil
  table = made ? Table.new : nil
  fault = made ? Fault.new("a") : nil
  row = made ? Row.new(1) : nil
  tell("Text #{time}") { [text == 2, text == 3, text != 2] }
  tell("List #{time}") { [list == 2, list == 3, list != 2] }
  tell("Table #{time}") { [table == 2, table == 3, table != 2] }
  tell("Fault #{time}") { [fault == 2, fault == 3, fault != 2] }
  tell("Row #{time}") { [row == 2, row == 3, row != 2] }
end
compared("first", true)
compared("nil", false)

class Text
  def ==(o) = o == 3
end
class List
  def ==(o) = o == 3
end
class Table
  def ==(o) = o == 3
end
class Fault
  def ==(o) = o == 3
end
class Row
  def ==(o) = o == 3
end
compared("with its own", true)
