# A class named Array in a module has its own map; the core Array still runs the alias of Enumerable's.
module Enumerable
  alias collect2 map
end
module M
  class Array
    def map = :other
  end
end
p [1, 2].collect2 { |x| x + 1 }
p M::Array.new.map
