class H; end
p H.public_method_defined?(:qux)
p H.instance_method(:qux) rescue p :none
class H
  def qux = 1
end
