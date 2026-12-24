module HA; def hi = "A"; end
module HB; def hi = "B"; end
class K
  class << self
    include HA
    alias_method :hello, :hi
    include HB
  end
end
puts K.hello, K.hi
