# const_get's answer is sent a name an Array does not have, and the rescue appends to the NoMethodError's receiver, the table: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  begin
    Object.const_get(["Grown::LIST", "Grown"][ARGV.size]).new
  rescue NoMethodError => e
    e.receiver << :side
  end
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
