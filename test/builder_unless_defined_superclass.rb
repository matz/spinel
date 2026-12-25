class Base
  class Bar; def c = 3; end
end
class Outer < Base
  Bar = Class.new { def b = 1 } unless defined?(Bar)
  class Bar; def k = 2; end
end
o = Outer::Bar.new
p o.k
p((o.b rescue :nob))
