Base = Struct.new(:x)
class << Base
  alias make []
end
class Middle < Base
  def self.build = make(1)
end
class Child < Middle
end
p Child.build.class, Child.build.x
R = Struct.new(:x)
class << R
  alias saved []
end
class C < R
  class << self
    undef saved
  end
  def self.build = saved(1)
end
begin
  p C.build
rescue NoMethodError => e
  p e.name
end
