module Outer
  Struct = Class.new { def b = 1 } unless defined?(Struct)
  class Struct; def k = 2; end
end
o = Outer::Struct.new
p o.k
p((o.b rescue :nob))
