# The rescue reads the NoMethodError's receiver, the table, by a send of the name as a String, and appends to it: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  begin
    Object.const_get(["Grown::LIST", "Grown"][ARGV.size]).new
  rescue NoMethodError => e
    e.public_send("receiver") << :side
  end
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
