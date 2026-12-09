class Base
  attr_reader :count, :flag, :span
  def initialize
    @count = 7
    @flag = true
    @span = 2..5
  end
end

class Child < Base
end

raw = Child.allocate
class Child
  def self.allocate = :pooled
end

p raw.count
p Child.allocate
p Child.new.count
p raw.flag, raw.span
p Child.new.flag, Child.new.span
