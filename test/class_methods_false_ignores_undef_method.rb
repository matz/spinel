class Q
  def self.q1; end
  def self.q3; end
  class << self; undef_method :q3; end
end
p Q.methods(false).sort
class P
  def self.p2; end
  class << self; remove_method :p2; end
end
p P.methods(false)
