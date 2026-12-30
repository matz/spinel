# self.class.allocate in a method that a class below, with an allocate of its
# own, inherits: that class's method answers there.
class Item
  attr_accessor :t
  def initialize(t = "x") = @t = t
  def blank = self.class.allocate
  def on(m) = self.class.send(m)
  def self.title = "T"
end
class Sub < Item
  def self.allocate
    a = super
    a.t = "sub"
    a
  end
end
class Low < Sub; end
class Raw < Item; end
[Item, Sub, Low, Raw].each do |k|
  i = k.new
  p i.blank.class, i.blank.t, i.on(ARGV[0] || :allocate).t, i.on(ARGV[0] || :title)
end

# ...by a singleton accessor of the name, and where `class` is the program's own
class Plain
  def blank = self.class.allocate
end
class Given < Plain
  class << self
    attr_accessor :allocate
  end
end
Given.allocate = :custom
p Given.new.blank, Plain.new.blank.class

class Factory
  def self.allocate = :factory
end
class Made
  def class = Factory
  def blank = self.class.allocate
end
class Made2 < Made; end
p Made2.new.blank
class Read
  def blank = self.class.allocate
end
class Read2 < Read
  attr_reader :class
  def initialize = @class = Factory
end
p Read2.new.blank
