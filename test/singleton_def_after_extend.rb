# A method defined on an object that a module has extended comes before the module's: its super runs the module's.
class Animal
  def speak = "hi"
  def other = "other"
end

module Loud
  attr_accessor :tag
  def speak = "loud " + super
  def more = "more"
end

module Polite
  def speak = "polite " + super
end

a = Animal.new
a.extend(Loud)
p a.speak
def a.speak = "own " + super
p a.speak, a.more, a.other

# `class << obj` and define_singleton_method
b = Animal.new
b.extend(Loud)
class << b
  def speak = "body " + super
  def more = super + "!"
end
p b.speak, b.more

c = Animal.new
c.extend(Loud)
c.define_singleton_method(:speak) { "block " + super() }
p c.speak

# a constant, and an instance variable
D = Animal.new
D.extend(Loud)
def D.more = "own " + super
p D.more, D.speak

class Keeper
  def initialize
    @a = Animal.new
    @a.extend(Loud)
    def @a.speak = "kept " + super
  end

  def go = @a.speak
end
p Keeper.new.go

# several modules
e = Animal.new
e.extend(Loud)
e.extend(Polite)
def e.speak = "own " + super
p e.speak

f = Animal.new
f.extend(Loud, Polite)
def f.speak = "own " + super
def f.fresh = speak + "?"
p f.speak, f.fresh, f.singleton_methods.sort

# an attribute of the module
g = Animal.new
g.extend(Loud)
g.tag = 3
def g.tag = [super]
p g.tag

# a second def of the object's own replaces the first, and its super passes over it
h = Animal.new
h.extend(Loud)
def h.speak = "one " + super
def h.speak = "two " + super
p h.speak

# in a loop
2.times do
  i = Animal.new
  i.extend(Loud)
  def i.speak = "own " + super
  p i.speak
end
