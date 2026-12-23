# A superclass written as a path to a constant that names a builtin class
# gives the subclass that builtin's methods.
module M
  Obj = Array
  Map = Hash
  Str = String
  Span = Range
end

module N
  Obj = M::Obj
end

class List < M::Obj
end

class Table < M::Map
  def names = keys
end

class Name < ::M::Str
end

class Row < M::Span
end

class Pair < N::Obj
end

list = List.new
list << 1
p list, list.class, List.superclass, list.size

table = Table.new
table[:a] = 1
p table, table.names, Table.superclass

name = Name.new("ab")
p name, name.upcase, Name.superclass

p Row.new(1, 3).to_a, Row.superclass
p Pair.new(2, 0), Pair.ancestors.include?(Array)

# A builtin that cannot be subclassed leaves a plain object, which answers
# the subclass's own methods.
module Held
  Job = Thread
  Code = Proc
  Count = Integer
end

class Worker < Held::Job
  def self.kind = :worker
end

class Callable < Held::Code
  def two = 2
end

class Tally < Held::Count
  def self.zero = 0
end

p Worker.kind, Callable.new { 3 }.two, Tally.zero, Tally.superclass
