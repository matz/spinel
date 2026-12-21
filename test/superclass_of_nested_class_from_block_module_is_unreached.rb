# a bare superclass name does not reach a class nested in a module opened in a block
1.times do module Views
  class Base; end
  class Inner < Base; end
end end
begin
  class Bypass < Base; end
  p Bypass.superclass
rescue NameError => e
  puts e.message
end
module Search
  begin
    class Bypass < Base; end
  rescue NameError => e
    puts e.message
  end
end
p Views::Inner.superclass

2.times do |i| module Widgets
  class Root; end
end end
include Widgets
class Leaf < Root; end
p Leaf.superclass
