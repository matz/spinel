module Reader
  attr_reader :n
end
module Outer
  include Reader
end
Low.helpers(Outer)
