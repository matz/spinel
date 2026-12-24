class Ed
  def m1 = send(:singleton_methods)
  def m2 = public_send(:public_methods).include?(:m1)
end
p Ed.new.m1
p Ed.new.m2
