class A; def pub = 1; end
p A.new.public_methods(false).sort
p A.instance_methods(false).sort
class A; def late = 6; end
p A.instance_methods(false).sort
