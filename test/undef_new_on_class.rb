# `new` undefined on a class's side: every call that reaches the class finds no
# method, and the class's own makers still work.
def report
  p yield
rescue NoMethodError, NameError => e
  puts e.message
end

class Unit
  class << self
    undef_method :new
  end
  attr_reader :n
  def self.of(n)
    unit = allocate
    unit.send(:initialize, n)
    unit
  end
  def self.bare = new
  def self.on_self = self.new(1)
  def self.in_block = [1].map { new }
  def initialize(n) = @n = n
  def again = self.class.new(2)
end
p Unit.of(3).n
report { Unit.new(1) }
report { Unit.bare }
report { Unit.on_self }
report { Unit.in_block }
report { Unit.of(3).again }
report { [Unit, String][ARGV.size].new(1) }

# a class below that has its own is built by it
class Base
  class << self
    undef_method :new
  end
  def self.on_self = self.new(1)
end
class Made < Base
  def self.new(*) = :made
end
p Made.on_self, Made.new

# a subclass of a builtin
class List < Array
  class << self
    undef_method :new
  end
end
class Table < Hash
  class << self
    undef_method :new
  end
end
class Text < String
  class << self
    undef_method :new
  end
end
report { List.new }
report { List.new(3) }
report { Table.new }
report { Text.new("x") }

# the class's method_missing is asked
class Asked
  class << self
    undef_method :new
  end
  def self.method_missing(name, *args) = [name, args]
  def self.respond_to_missing?(*) = true
end
p Asked.new(1), Asked.new

# another builtin method of a class, from a class method
class Nameless
  class << self
    undef_method :name
    undef_method :allocate
  end
  def self.label = name
  def self.label_on_self = self.name
  def self.blank = allocate
end
report { Nameless.label }
report { Nameless.label_on_self }
report { Nameless.blank }

# defined again after the undef
class Again
  class << self
    undef_method :name
  end
  def self.label = name
  def self.name = "again"
end
p Again.label

# the error's receiver and text are the class that runs the method
class Base
  class << self
    undef_method :name
  end
  def self.label = name
  def self.label_on_self = self.name
end
class Sub < Base; end
[Base, Sub].each do |k|
  begin
    k.label
  rescue NameError => e
    p e.class, e.message, e.receiver
  end
  begin
    k.label_on_self
  rescue NameError => e
    p e.class, e.message, e.receiver
  end
end

# self.class in a class method is Class, which has the name
class Leaf
  class << self
    undef_method :name
  end
  def self.kind = self.class.name
  def kind = self.class.name
end
p Leaf.kind
report { Leaf.new.kind }

# a name given back by a later extend is still undefined on the class
module Named
  def name = "Named!"
end
class Extended
  class << self
    undef_method :name
  end
  def self.label = name
  extend Named
end
report { Extended.label }

# a class's own to_s and inspect are asked until an undef takes them away
class Shown
  def self.to_s = "shown"
  def self.inspect = "inspected"
end
puts Shown, "#{Shown}"
p Shown
class Shown
  class << self
    undef_method :to_s
    undef_method :inspect
  end
end
