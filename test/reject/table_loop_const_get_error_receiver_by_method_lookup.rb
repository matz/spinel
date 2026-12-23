# A rescue takes the Method of a name it builds and calls it with a name it builds, reading the NoMethodError's receiver, the table, and appending to it: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  def self.peel(e, name) = e.public_send(name)
  begin
    Object.const_get(["Grown::LIST", "Grown"][ARGV.size]).new
  rescue NoMethodError => e
    Grown.method("pe" + "el").call(e, "rece" + "iver") << :side
  end
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
