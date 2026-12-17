# spinel: reject-unsupported: a dynamic instance_method capture spanning an undef
class A
  def m = :ok
end
class B < A
end
k = ARGV.empty? ? B : A
capture = -> { k.instance_method(:m) }
p capture.call.owner
class B
  undef_method :m
end
begin
  p capture.call.owner
rescue NameError => e
  p e.name, e.receiver
end
