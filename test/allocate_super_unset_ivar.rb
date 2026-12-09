# A class's own allocate whose super reaches Class#allocate makes an
# object past initialize: its unset Boolean ivar reads nil
class K
  def self.allocate = super()
  def initialize = @f = true
  def f = @f
end
p K.allocate.f
p K.new.f
