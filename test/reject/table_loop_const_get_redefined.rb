# The program's own const_get appends to the table it answers, though the call drops the answer: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Object
  def self.const_get(name) = super(name).push(:side)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  Object.const_get(["Grown::LIST", "Grown"][ARGV.size])
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
