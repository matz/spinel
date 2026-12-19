module P
  module B; end
  def self.bad = x = raise("x")
  def self.good = P
  def self.good2 = (y = P)
end
p defined?(P.bad::B)
p defined?(P.good::B)
p defined?(P.good2::B)
p defined?(P.good::Z)
p defined?(P.nope::B)
