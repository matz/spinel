# A bare Kernel function's call in an inherited method, where a subclass names the function by an alias: its instances
# answer with the alias's method, the others with Kernel's.
class Report
  def line(x, y) = printf("%d-%d\n", x, y)
  def show(x) = puts(x)
  def num(x) = format("%03d", x)
  def out(x) = print(x, "\n")
  def pick = rand
end

# alias, of a method with a rest
class Loud < Report
  def emit(*a) = p([:loud, a])
  alias printf emit
end
Report.new.line(1, 2)
Loud.new.line(3, 4)
Loud.new.show("kernel's")

# alias_method, and a class two below
class Marked < Report
  def say(x) = $stdout.write("<#{x}>\n")
  def pad(*a) = "own #{a}"
  alias_method :puts, :say
  alias_method :format, :pad
end
class Below < Marked
end
[Report.new, Marked.new, Below.new].each do |r|
  r.show("x")
  p r.num(5)
end

# an alias a module brings
module Shout
  def shout(x) = $stdout.write("#{x}!\n")
  alias puts shout
end
class Mixed < Report
  include Shout
end
Mixed.new.show("m")

# an alias of a method that itself has a Kernel function's name
class Swapped < Report
  def puts(*a) = $stdout.write("S#{a}\n")
  alias print puts
end
Report.new.out("r")
Swapped.new.out("s")

# an alias of a reader
class Fixed < Report
  attr_reader :value
  def initialize = @value = 42
  alias rand value
end
p Fixed.new.pick
p Report.new.pick.class

# an undef below the alias
class Mute < Marked
  undef puts
end
begin
  Mute.new.show("never")
rescue NoMethodError => e
  p e.name
end
