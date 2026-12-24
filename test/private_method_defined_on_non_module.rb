module Kernel; def krv; end; private :krv; end
[Kernel, Comparable, 3, nil].each do |v|
  begin; puts v.private_method_defined?(:krv).inspect; rescue NoMethodError; puts "NME"; end
end
