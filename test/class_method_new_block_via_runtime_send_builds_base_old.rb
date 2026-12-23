class Base
  def initialize(a, b) = (@a = a; @b = b)
  def self.build(x) = new(x, 9)
  def self.build3(x) = new(x, 9) { }
end
class SubOk < Base; end
%i[build build3].each do |m|
  p SubOk.send(m, 1).class
end
