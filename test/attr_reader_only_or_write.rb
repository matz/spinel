class O5; attr_reader :x; end
o = O5.new
begin; o.x ||= 1; p :no_error; rescue NoMethodError => e; puts e.message; end
p o.x
class O3; def x; @x; end; end
q = O3.new
begin; q.x ||= 1; p :no_error; rescue NoMethodError => e; puts e.message; end
p q.x
