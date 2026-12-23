# The rescue keeps the NoMethodError's receiver, the table, and appends to it once the read is done: the loop's names are not the literal's. (CRuby prints true.)
module Declares
  def field(name) = attr_accessor(name)
end
class Grown
  extend Declares
  LIST = [:up, :down]
  begin
    Object.const_get(["Grown::LIST", "Grown"][ARGV.size]).new
  rescue NoMethodError => e
    r = e.receiver
    r << :side unless r.equal?(self)
  end
  LIST.each { |name| field(name) }
end
p Grown.new.respond_to?(:side)
