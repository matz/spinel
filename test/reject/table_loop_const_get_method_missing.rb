# const_get's answer is passed to a name String does not have, and the method_missing it inherits from Object appends to it: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Object
  def self.method_missing(name, *args) = args[0] << :side
end
class Grown
  extend Declares
  LIST = [:up, :down]
  String.review(Object.const_get(["Grown::LIST", "Grown"][ARGV.size]))
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
