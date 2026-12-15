# --emit-rbs declares a module's method with what holds for the copy each
# class it is mixed into runs, not with the module's own body typed alone:
# Runner's run answers Job's work, and Named's name_of answers a String in
# A and an Integer in B.
module Runner
  def run(go) = go ? work : nil
end
class Job
  include Runner
  def work = 42
end
module Named
  def name_of(x) = label(x)
end
class A
  include Named
  def label(x) = x.to_s
end
class B
  include Named
  def label(x) = x * 2
end
p Job.new.run(true)
p A.new.name_of(1), B.new.name_of(2)
