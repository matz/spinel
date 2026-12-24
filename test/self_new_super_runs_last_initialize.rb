class K
  def initialize(a); puts "v1 #{a}"; end
  def self.new(*a); puts "self.new"; super; end
end
K.new(1)
class K
  def initialize(a, b); puts "v2"; end
end
K.new(1, 2)
