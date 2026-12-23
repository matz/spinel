V = Struct.new(:z) 
lam = -> { V.new(1) }
p lam.call
class V; def self.new(*a) = :custom; end
p lam.call
