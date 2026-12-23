module HA; def hi; "A"; end; end
module HB; def hi; "B"; end; end
class K
  include HA
  alias_method :hello, :hi
  include HB
end
k = K.new
puts k.hi
puts k.hello
