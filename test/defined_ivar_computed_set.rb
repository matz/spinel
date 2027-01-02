# defined?(@x) where the program sets @x only by instance_variable_set with a
# name the run makes: it answers whether the object has it then.
class Item
  def initialize = @id = 1
  def note? = defined?(@note) ? true : false
  def what = defined?(@note)
  def note = @note
  def put(name, v) = instance_variable_set(name, v)
end

class Part < Item
  def below = defined?(@note)
end

a = Item.new
b = Part.new
p a.note?, a.what, a.note, b.below
a.put("@no" + "te", 3)
p a.note?, a.what, a.note, b.below, b.note?
b.put("@no" + "te", nil)
p b.below, b.note?, b.note
a.put("@i" + "d", 2)
p a.what
p Item.new.what

# a name nothing sets
class Bare
  def x = defined?(@x)
  def y = defined?(@y)
  def initialize = @y = 1
end
p Bare.new.x, Bare.new.y
