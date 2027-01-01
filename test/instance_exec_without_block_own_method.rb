# A method of the program's named instance_exec or instance_eval is called
# as any other with no block.
class Q
  def instance_exec(*a) = [:own, a]
  def instance_eval = :own_eval
  def go = [instance_exec(1), instance_eval]
end

p Q.new.instance_exec(1, 2), Q.new.instance_eval, Q.new.go
