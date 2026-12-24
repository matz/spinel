module Kernel; def zork2(*a) = :kz; end
class A; end
p zork2
p A.new.instance_eval { zork2 }
