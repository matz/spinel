class Object; private def top = "t"; end
module Mx; def top = "mx"; end
begin
  puts Integer.top
rescue NoMethodError => e
  puts "NME #{e.message}"
end
