Base = Struct.new(:x)
class Base
  class << self
    alias saved []
  end
  def self.wrap
    self.send(:saved)
  end
end
class Child < Base
  class << self
    alias saved name
  end
end
p Child.wrap
p Child.saved
