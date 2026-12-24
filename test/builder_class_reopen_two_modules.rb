module Outer
  Bar = Class.new do
    def b = 1
  end
  class Bar
    def k = 2
  end
end
module Other
  Bar = Class.new { def b = 7 }
  class Bar; def k = 8; end
end
p Outer::Bar.new.k
p Other::Bar.new.k
