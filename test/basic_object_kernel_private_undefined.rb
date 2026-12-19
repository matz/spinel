# A BasicObject has no Kernel: its private names are undefined, not private
begin; BasicObject.new.format("x"); rescue NoMethodError => e; puts e.message; end
begin; BasicObject.new.puts("x"); rescue NoMethodError => e; puts e.message; end
begin; Object.new.format("x"); rescue NoMethodError => e; puts e.message; end
class B < BasicObject; end
begin; B.new.format("x"); rescue NoMethodError => e; puts e.message; end
