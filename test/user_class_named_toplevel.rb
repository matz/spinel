# A program's own class may be named Toplevel: it is a class like any other,
# apart from the compiler's pseudo-class that holds main's ivars.
class Toplevel
  @count = 0
  class << self
    attr_accessor :count
  end

  def initialize(name)
    @name = name
    Toplevel.count += 1
  end

  def hi = "user #{@name}"
end

@greeting = "main"

def main_greeting = @greeting

p Toplevel.new("a").hi
p Toplevel.new("b").hi
p Toplevel.count
p main_greeting
p @greeting
p Toplevel.name
