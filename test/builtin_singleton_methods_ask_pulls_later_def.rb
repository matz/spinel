def d = Math.method(:sqrt).call(4)
def s = Math.methods(false).include?(:sqrt)
p d
module Math; def self.sqrt(x) = :mine; end
p d
