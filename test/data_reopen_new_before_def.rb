V = Data.define(:z)
def vn = V.new(z: 1)
p vn
class V; def self.new(*a, **k) = :custom; end
p vn
