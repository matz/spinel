class K
  def self.new(*a); o = super; puts "after"; o; end
  def initialize(a); puts "v1"; end
end
K.new(1)
class K
  def initialize(a); puts "v2"; end
end
K.new(1)
