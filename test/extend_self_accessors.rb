# `obj.extend(M)` of an object whose method gives it `class << self` accessors
# of its own leaves it those accessors.
module Named
  def x = 11
end
module Tagged
  def z = 22
end

class Holder
  def open_y
    class << self; attr_accessor :y; end
    self
  end
end

o = Holder.new
o.extend(Named)
o.open_y
o.y = 7
p o.y
p o.x

first = Holder.new
first.open_y
first.y = "seven"
first.extend(Named)
first.extend(Tagged)
p first.y
p first.x
p first.z
def first.w = 33
p first.w
p first.y
p first.is_a?(Named)
p first.class
p first.dup.class
[first, Holder.new].each { |q| p q.respond_to?(:y) }

# Between two `extend` calls the second module's methods do not show.
module Early
  def v = 1
end
module Late
  def v = 2
end
mid = Holder.new
mid.open_y
mid.y = 7
mid.extend(Early)
p mid.v
mid.extend(Late)
p mid.y
p mid.v

# The later of a singleton def and the accessor of its name is the one that
# answers.
after = Holder.new
after.open_y
after.y = 7
def after.y = 99
p after.y

before = Holder.new
def before.y = 98
p before.y
before.open_y
before.y = 8
p before.y

# The object stays of the class the program wrote, extended or not.
seen = Holder.new
p seen.instance_of?(Holder)
seen.extend(Named)
p seen.instance_of?(Holder)
p seen.class

# a Method taken of the accessor keeps calling it after a def of the name
kept = Holder.new
kept.extend(Named)
kept.open_y
kept.y = 7
held = kept.method(:y)
writer = kept.method(:y=)
def kept.y = 99
p held.call
p kept.y
writer.call(8)
p held.call
p kept.y

# a def that replaced an accessor stays through a later def of another name
stays = Holder.new
stays.extend(Named)
stays.open_y
stays.y = 7
def stays.y = 99
def stays.w = 1
p stays.y
p stays.w

# and the accessor statement run again gives the accessor back
stays.open_y
p stays.y
stays.y = 5
p stays.y
