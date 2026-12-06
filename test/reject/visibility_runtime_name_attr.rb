# spinel: reject-unsupported: unsupported send with a runtime method name
# ... where a send of a visibility the run picks may close an attr_reader's method.
module Visibility
  def visibility_of(method) = private_method_defined?(method) ? :private : :public
  def apply(method)
    visibility = visibility_of(method)
    send(visibility, method)
  end
end
class Box
  extend Visibility
  attr_reader :size
  def own = 1
  apply :size
end
p Box.new.own
