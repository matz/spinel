# A nearer reader overrides an inherited method. A def in the
# reader's own class wins the tie.
class Parent
  def mark = :parent
end

class Child < Parent
  attr_reader :mark
  def initialize = @mark = :child
end

class Both < Parent
  attr_reader :mark
  def mark = :method
end

def read_mark(receiver, name)
  receiver.send(name.dup)
end

p read_mark(Parent.new, "mark")
p read_mark(Child.new, "mark")
p read_mark(Both.new, "mark")
