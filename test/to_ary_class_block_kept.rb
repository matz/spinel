# Class-side to_ary on a boxed receiver keeps its block
class K
  def self.to_ary = yield
end
def convert(r) = r.to_ary { :kept }
[[1], K].each { |r| p convert(r) }
