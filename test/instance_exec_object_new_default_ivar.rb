# An optional block parameter's default that writes an instance variable, in a
# block instance_exec runs on a plain Object: it is the object's.
@d = 7
p(Object.new.instance_exec { |a = (@d = 1)| [a, @d] })
p @d
