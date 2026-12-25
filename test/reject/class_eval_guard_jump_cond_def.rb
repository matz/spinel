# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for by respond_to?, method_defined?, instance_methods and their kin
# A def a class_eval block skips with `next` is asked about like one under a
# hand-written `unless`: not by a name only the run time knows.
T = ARGV.size
module Mo; end
Mo.module_eval do
  next if T == 1
  def m1 = 1
end
class C
  include Mo
end
p C.new.respond_to?("m#{T + 1}")
