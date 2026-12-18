R = Struct.new(:x)
class << R
  alias saved []
end
class C < R
  class << self
    attr_reader :saved
    def build
      saved
    end
  end
  @saved = :child
end
p C.build
