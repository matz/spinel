# A block forwarded through `__send__(m, &b)` is emitted in every arm the
# name can select; sort's comparator arm typed its body with the parameter
# pinned to the element and left it so, and the each arm read the boxed
# parameter as an Integer (#12853)
def fwd(m, *a, &b) = [3, 1, 2].__send__(m, *a, &b)
fwd(:each) { |x| print x }
puts
p fwd(:sort)
p fwd(:sort) { |a, b| b <=> a }
p fwd(:each_slice, 2).to_a

class Delegator < BasicObject
  def initialize(obj) = __setobj__(obj)
  def __getobj__ = ::Kernel.raise(::NotImplementedError)
  def __setobj__(obj) = ::Kernel.raise(::NotImplementedError)
  def method_missing(m, *args, &block)
    __getobj__.__send__(m, *args, &block)
  end
  def respond_to_missing?(m, priv) = __getobj__.respond_to?(m, priv)
end
class SimpleDelegator < Delegator
  def __getobj__ = @delegate_sd_obj
  def __setobj__(obj)
    @delegate_sd_obj = obj
  end
end
s = SimpleDelegator.new([3, 1, 2])
s.each { |x| print x }
puts
p s.map { |x| x * 2 }
p s.sort, s.size
p s.each_slice(2).to_a
