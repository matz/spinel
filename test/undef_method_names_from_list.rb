# undef_method and remove_method over a list whose names the program builds:
# the names are read as the edits run.
class Base
  def width = :base
end

class Shape < Base
  def width = :own
  def depth = :deep

  def self.remove_all(names) = names.each { |name| remove_method(name) }
  def self.undef_all(names) = names.each { |name| undef_method(name) }
end

stem = "htdiw".reverse
p Shape.new.width, Shape.new.depth
Shape.remove_all(["#{stem[0, 3]}th"])
p Shape.new.width, Shape.new.depth
Shape.undef_all(["#{stem[0, 3]}th", "depth"])
%i[width depth].each do |name|
  p Shape.new.public_send(name)
rescue NoMethodError => e
  puts e.message
end
