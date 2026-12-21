module WithKernel
  include Kernel
  def example = :old
  remove_method :example
end
def included_name
  p WithKernel.instance_method(:example).name
end
module Kernel
  def example = :inherited
end
included_name
