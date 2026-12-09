class Base
  attr_reader :count
  def initialize = @count = 7
end

class Pooled < Base
  def self.allocate = :pooled
end

class Other < Pooled
end

p Pooled.allocate
p Other.allocate
p Base.new.count
p Other.new.count
