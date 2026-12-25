module HA; def hi = "A"; end
module HB; def hi = "B"; end
module Mix
  include HA
  alias_method :hello, :hi
  include HB
end
class K; include Mix; end
puts K.new.hello, K.new.hi
