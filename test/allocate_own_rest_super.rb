# An own allocate that hands its rest and block on by super runs, and builds the class; with arguments the super
# raises the ArgumentError of Class#allocate, which takes none.
class K
  attr_accessor :v
  def self.allocate(*a, &b)
    $hit = $hit.to_i + 1
    o = super
    o.v = $hit
    o
  end
  def initialize = @v = :init
end
k = K.allocate
p k.class, k.v, $hit, K.new.v, $hit
begin
  K.allocate(1, 2)
rescue ArgumentError => e
  p e.message, $hit
end
class S < K; end
p S.allocate.class, $hit
