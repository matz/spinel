class H; end
p H.new.methods.include?(:qux)
p H.instance_methods.include?(:qux)
class H
  def qux = 1
end
