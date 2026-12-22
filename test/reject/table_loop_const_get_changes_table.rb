# const_get of a computed name hands out the table and the program appends to it ahead of the loop: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
def grow(name)
  list = Object.const_get(name)
  list << :side
end
class Grown
  extend Declares
  LIST = [:up, :down]
  grow(["Grown::LIST", "Grown"][ARGV.size])
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
