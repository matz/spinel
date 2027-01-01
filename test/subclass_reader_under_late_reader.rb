# A superclass's reader made after a call of the name does not stand in front
# of the one the subclass has of its own.
class Base
  def ask = self.label
  def pick(n) = send(n)
end

class Sub < Base
  attr_reader :label

  def initialize = @label = "sub's"
end

class Leaf < Sub
  def initialize = @label = "leaf's"
end

p Sub.new.ask, Sub.new.pick([:label, :ask][0])
begin
  Base.new.ask
rescue NoMethodError => e
  puts e.class
end

class Base
  attr_reader :label

  def initialize = @label = "base's"
end

[Base, Sub, Leaf].each do |k|
  o = k.new
  p o.ask, o.pick([:label, :ask][0]), o.label
end
