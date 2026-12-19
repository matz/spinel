class Base
  class Opts < Struct.new(:z)
    def hi = "z=#{z}"
  end
end

module Other
  class Opts < Struct; end
end

class Sub < Base
  W = Opts.new(:a)
  def self.show = [W.class.to_s, W.hi, W.z]
end

p Sub.show
p Sub::W
