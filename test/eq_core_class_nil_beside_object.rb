# spinel: share
# nil in a variable of a class below a core class answers by the `==` the program
# gives Object, with a value of any type, where the class's own answers true or
# false and is closed later.

class Object
  def ==(o) = o.is_a?(Integer) ? 7 : nil
end
class Text < String
  def ==(o) = o.equal?(3)
end
class List < Array
  def ==(o) = o.equal?(3)
end
class Table < Hash
  def ==(o) = o.equal?(3)
end
class Fault < StandardError
  def ==(o) = o.equal?(3)
end

def text(made)
  x = made ? Text.new("a") : nil
  p [(x == Text.new("a")) || :none, x == 3, x != 3]
end
def list(made)
  x = made ? List.new([1]) : nil
  p [(x == List.new([1])) || :none, x == 3, x != 3]
end
def table(made)
  x = made ? Table.new : nil
  p [(x == Table.new) || :none, x == 3, x != 3]
end
def fault(made)
  x = made ? Fault.new("a") : nil
  p [(x == Fault.new("a")) || :none, x == 3, x != 3]
end
[true, false].each do |made|
  text(made)
  list(made)
  table(made)
  fault(made)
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
text(false)
list(false)
table(false)
fault(false)
p((Text.new("a") == 3)) rescue puts $!.message
