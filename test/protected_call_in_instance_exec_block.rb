# A protected method called with an explicit receiver inside a block that
# instance_exec / instance_eval runs on an instance of the class: self is
# that instance, so the call is allowed.
class C
  def saved = 7
  protected :saved
end
class E < C; end
class D; end
c = C.new
p c.instance_exec { c.saved }
p c.instance_eval { c.saved }
p c.instance_exec(c) { |o| o.saved }
pr = proc { c.saved }
p c.instance_exec(&pr)
p E.new.instance_exec { c.saved }
p c.instance_exec { E.new.saved }
begin
  p D.new.instance_exec { c.saved }
rescue NoMethodError => e
  p e.message
end
begin
  p c.saved
rescue NoMethodError => e
  p e.message
end
