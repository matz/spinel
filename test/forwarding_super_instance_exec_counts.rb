class Svc
  def instance_exec(...) = super
end
p Svc.new.instance_exec(1) { |a| a }
p Svc.new.instance_exec(1, 2) { |a, b| b }
p Svc.new.instance_exec { 0 }
class Ev
  def instance_eval(...) = super
end
p Ev.new.instance_eval { self.class }
p Ev.new.instance_eval { 7 }
