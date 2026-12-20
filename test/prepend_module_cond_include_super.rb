# A `super` in a prepended module's method reaches a module that module
# includes only when the include has run: an include under an `if` that
# does not hold leaves the super on the class's own method.
module Loud
  def speak(x) = "LOUD#{x} " + super
end
module Soft
  include Loud if ARGV.size > 99
  def speak(x) = "soft " + super
end
class Dog
  def speak(x) = "woof#{x}"
  prepend Soft
end
class Cat
  def speak(x) = "meow#{x}"
  prepend Soft
end
class Pup < Dog
  def speak(x) = "pup " + super
end
puts Dog.new.speak(1), Cat.new.speak(2), Pup.new.speak(3)
p Pup.ancestors.take(4)
module Quiet
  def hush = "QUIET " + super
end
module Calm
  if ARGV.size > 99 then include Quiet end
  def hush = "calm " + super
end
class Base
  def hush = "base"
end
class Kid < Base
  prepend Calm
end
puts Kid.new.hush
module Shout
  def yell = "SHOUT " + super
end
module Mild
  include Shout if ARGV.size < 99
  def yell = "mild " + super
end
class Owl
  def yell = "hoot"
  prepend Mild
end
puts Owl.new.yell
module Only
  include Shout if ARGV.size > 99
end
class Bat
  def yell = "squeak"
  prepend Only
end
puts Bat.new.yell
