V = Struct.new(:z)
def vn = V.new(1)
p vn
class V; def self.new(*a) = :custom; end
p vn
