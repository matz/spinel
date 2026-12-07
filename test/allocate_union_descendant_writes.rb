class Base
  attr_reader :flag
  def initialize = @flag = true
  def setup = @flag = false
end
class Child < Base
  def setup = nil
end
[Base, Child].each do |k|
  o = k.allocate
  o.setup
  p o.flag
end
