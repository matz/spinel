class Base
  def self.pre(v = nil); @pre = v if v; @pre || name.downcase; end
end
module Loud
  def pre(v = nil); @pre = v.upcase if v; @pre || "loud"; end
end
class C < Base
  pre "c1"
  extend Loud if ARGV.empty?
  pre "c2"
end
p [C.instance_variable_get(:@pre), C.pre]
