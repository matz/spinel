# spinel: not-cruby -- the false annotation is applied and refused
# As mixin_include.rb, with the module in a second file: the refusal names
# the file the annotation is written in.
require_relative "mixin_req_part"

class Pair
  include Greeter
end

p Pair.new.twice(21)
