# A super from a builtin class's subclass reaches the builtin's method that
# a method body defines, as it stands when the super runs: `Sub.new(x)`
# makes a Sub (the record counts the allocate its construction becomes),
# so the body of Sub's method runs and its super asks the versions.
class String
  def self.one = (def tag(n) = n == :bar)
  def self.two = (def tag(n) = false)
end
class Name < String
  def tag(n) = n.end_with?("?") || super
end

class Array
  def self.first_cut = (def cut(n) = n * 2)
  def self.second_cut = (def cut(n) = n * 3)
end
class Row < Array
  def cut(n) = super + 1
end

class Hash
  def self.open_door = (def door(k) = key?(k))
  def self.shut_door = (def door(k) = false)
end
class Table < Hash
  def door(k) = super || k == :any
end

String.one
p Name.new("x").tag(:bar), Name.new("x").tag(:q?)
String.two
p Name.new("x").tag(:bar), Name.new("x").tag(:q?)

Array.first_cut
p Row.new([1]).cut(5)
Array.second_cut
p Row.new([1]).cut(5)

Hash.open_door
t = Table.new
t[:k] = 1
p t.door(:k), t.door(:any), t.door(:no)
Hash.shut_door
p t.door(:k), t.door(:any)
