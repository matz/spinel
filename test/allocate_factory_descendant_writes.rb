class Base
  attr_reader :flag
  def initialize = @flag = true
  def setup = @flag = false

  def self.make
    o = allocate
    o.setup
    o
  end
end

class Child < Base
  def setup = nil
end

p Base.make.flag
p Child.make.flag
p Child.new.flag
