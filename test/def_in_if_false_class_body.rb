class A
  if false
    def x = 1
  end
end
p A.new.respond_to?(:x)
p A.instance_methods(false).include?(:x)
