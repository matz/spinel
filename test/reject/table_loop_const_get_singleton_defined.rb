# The program gives Object a const_get of its own by define_singleton_method, which appends to the table it answers: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Object
  define_singleton_method(:const_get) { |name| super(name).push(:side) }
end
class Grown
  extend Declares
  LIST = [:up, :down]
  Object.const_get(["Grown::LIST", "Grown"][ARGV.size])
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
