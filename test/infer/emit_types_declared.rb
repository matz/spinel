class Box
  attr_reader :value
  def initialize(value) = @value = value
  def unused(x) = [x].map { |n| n.to_s }
  def on?(flag) = flag ? 1 : 0
  def used = [1].map { |n| n + 1 }
end
p Box.new(1).value, Box.new("a").value
p Box.new(1).used, Box.new(1).on?(nil)
2.times { |i| p i }

class Label < String; end
class Source
  #: () -> String
  def title = Label.new("label")
end
p Source.new.title
