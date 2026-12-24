# each on an Enumerator of map collects what const_get answers in its block,
# and the program appends to the table through it ahead of the loop: the
# loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  def self.grab(names)
    each_name = names.map
    each_name.each { |n| Grown.const_get(n) }
  end
  grab(["LIST"]).first << :side
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
