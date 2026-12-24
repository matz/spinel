class A; private def secret = "s"; end
class Object; private def top = "t"; end
begin; p A.new.public_send(:secret); rescue NoMethodError => e; puts "NME"; end
begin; p A.new.public_send(:top); rescue NoMethodError => e; puts "NME"; end
begin; p 5.public_send(:top); rescue NoMethodError => e; puts "NME"; end
