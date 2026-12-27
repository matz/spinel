# A method that Object and the object's class both have, on an unset variable
# read through a reader: nil runs Object's. An object `new` answers is not nil,
# whatever type Object's method of the name answers.
class Object
  def label = "object"
  def last = :object
  def count_up = yield(:object)
end

class In
  def label = "in"
end

class List < Array
  def last = super
  def count_up = yield(size)
end

class Holder
  attr_reader :nx
  def fill = (@nx = In.new; self)
end

h = Holder.new
p h.nx.label
x = h.nx
p x.label
h.fill
p h.nx.label, h.nx.last
x = h.nx
p x.label
p List.new([1, 2]).last
List.new([1, 2]).count_up { |v| p v }
