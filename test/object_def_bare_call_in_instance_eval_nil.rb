class A; def initialize = @v = 1; end
class Object; def zork2 = :oz; end
p A.new.instance_eval { zork2 }
