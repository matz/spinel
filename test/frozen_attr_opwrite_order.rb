class O; attr_accessor :x; end
o = O.new; o.x = 5; o.freeze
begin; o.x += (puts "rhs"; 1); rescue => e; p e.class; end
begin; o.x &&= (puts "rhs3"; 1); rescue => e; p e.class; end
