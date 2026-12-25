class Object; def zed = "oz"; end
class BasicObject; end
class B1 < BasicObject; def zed = super; end
def try(n); r = yield; puts "#{n}: #{r}"; rescue NoMethodError => e; puts "#{n}: NME"; end
try(:b1) { B1.new.zed }
