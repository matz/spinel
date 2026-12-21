# A class-body `extend M if cond` that does not run, another module
# extended after it, then M extended again: M comes in front.
module Speak
  def hello = "speak"
end
module Loud
  def hello = "loud"
  def volume = 11
end
class Console
  extend Loud if ARGV.size > 99
end
Console.extend(Speak)
p Console.hello
p Console.respond_to?(:volume)
Console.extend(Loud)
p Console.hello
p Console.volume
Console.extend(Speak)
p Console.hello

module Base
  def name = "base"
end
module Wrap
  def name = "wrap(" + super + ")"
end
class Box
  extend Wrap if ARGV.size > 99
end
Box.extend(Base)
p Box.name
Box.extend(Wrap)
p Box.name
