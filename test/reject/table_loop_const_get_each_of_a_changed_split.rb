# The program's String#split answers an Enumerator of map, whose each collects
# what const_get answers in its block, and the program appends to the table
# through it ahead of the loop. (CRuby prints true.)
class String
  def split(*) = [self].map
end
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  def self.grab(names) = names.gsub("-", "_").split("/").each { |n| Grown.const_get(n) }
  grab("LIST").first << :side
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
