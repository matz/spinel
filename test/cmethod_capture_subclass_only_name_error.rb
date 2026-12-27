# method(:name) in a class method, where only a subclass defines the class
# method: the class itself raises NameError naming its singleton class, and
# the subclass captures its own.
class Lacks
  def self.two
    method(:only)
  rescue NameError => e
    [e.class, e.message]
  end
end
class Sub < Lacks
  def self.only = 1
end
p Lacks.two

class Holder
  def self.three
    method(:only)
  rescue NameError => e
    [e.class, e.message]
  end
end
class Kid < Holder
  def self.only = 2
end
p Kid.three.call
p Holder.three
