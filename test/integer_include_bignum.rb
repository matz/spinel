module Ext
  module Core
    def twice(k = 0) = self * 2 + k
    def bit_length = :hidden
    def own = :hidden
  end

  module Extra
    include Core
    def tag = :extra
    def version = :first
  end
end

class Integer
  def own = self + 5
  include Ext::Extra
end

p 5.twice, (2**64).twice(1), (2**64).tag
[5, 2**70, -(2**70), "x"].each do |x|
  next unless x.is_a?(Integer)
  p x.twice(3), x.tag, x.own, x.bit_length
end

p (2**70).version
module Later
  def version = :later
  def own = :hidden
end
class Integer
  include Later
end
p (2**70).version, (2**70).own
class Integer
  def version = :integer
end
p (2**70).version
