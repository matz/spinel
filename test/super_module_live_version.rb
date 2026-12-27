# A super into a module's method that a reopening of the module redefines
# later runs the version live at the call, through a method of the including
# class, a subclass's, and another module's between them.
module Loud
  def say(x) = "loud #{x}"
end
module Calm
  def say(x) = "calm(#{super})"
end
class Base
  def say(x) = "base #{x}"
end
class One < Base
  include Loud
  def say(x) = "one[#{super}]"
end
class Two < Base
  include Loud
  include Calm
  def say(x) = "two[#{super(x + 1)}]"
end
class Three < Two
  def say(x)
    r = [super, yield(x)]
    r
  end
end
def all(x) = [One.new.say(x), Two.new.say(x), Three.new.say(x) { |y| y * 2 }]
p all(1)
module Loud
  def say(x) = "LOUD <#{super}>"
end
p all(2)
module Calm
  def say(x) = "zen(#{super})"
end
p all(3)
module Loud
  def say(x) = [:list, x].inspect
end
p all(4)
class One
  def say(x) = "uno[#{super}]"
end
p all(5)

module Counted
  def initialize(*a)
    @log = [:first, *a]
    super()
  end
  attr_reader :log
end
class Widget
  include Counted
  def initialize(x) = super(x, :w)
end
p Widget.new(1).log
module Counted
  def initialize(*a)
    @log = [:second, *a]
    super()
  end
end
p Widget.new(2).log
