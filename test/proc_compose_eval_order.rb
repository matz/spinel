# Verify receiver-before-argument evaluation order for Proc/Method >> and <<,
# including boxed-receiver >> with bound and unbound Methods.

$log = []

def mk_proc(tag, &blk)
  $log << tag
  blk
end

f1 = mk_proc(:r1) { |x| x + 1 } >> mk_proc(:a1) { |x| x * 10 }
p [:rshift, $log.dup, f1.call(3)]

$log.clear
f2 = mk_proc(:r2) { |x| x + 1 } << mk_proc(:a2) { |x| x * 10 }
p [:lshift, $log.dup, f2.call(3)]

class BoxedComposeHost
  def add2(x)
    x + 2
  end
end

host = BoxedComposeHost.new
box_bound = [host.method(:add2), 1]
box_unbound = [BoxedComposeHost.instance_method(:add2), 1]

def pick(arr, tag)
  $log << tag
  arr[0]
end

$log.clear
f3 = pick(box_bound, :rb) >> mk_proc(:ab) { |x| x * 3 }
p [:boxed_bound, $log.dup, f3.call(4)]

$log.clear
err = nil
begin
  pick(box_unbound, :ru) >> mk_proc(:au) { |x| x * 3 }
rescue NoMethodError => e
  err = e.class.name
end
p [:boxed_unbound, $log.dup, err]
