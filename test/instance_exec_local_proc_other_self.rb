# A Proc held in a local that instance_exec runs, and that is also called
# as it is or run on a second class, has the self of each run.
def name = :main
class Other
  def name = :other
end
pr = proc { name }
p pr.call
p Other.new.instance_exec(&pr)
class A; def name = :a; end
class B; def name = :b; end
pr2 = proc { name }
p A.new.instance_exec(&pr2), B.new.instance_exec(&pr2)
q = proc { |x| [name, x] }
p q.(1), A.new.instance_exec(2, &q), q[3]
l = lambda { name }
p [1].map { l.call }, B.new.instance_exec(&l)
