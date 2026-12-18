class Object; private :to_s; end
begin; p STDOUT.to_s; rescue NoMethodError => e; puts "NoMethodError"; end
