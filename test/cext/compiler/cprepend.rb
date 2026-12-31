class NativePlain
  def greet(text) = "plain " + text
  def other = "other"
end
module PlainMixin
  def greet(text) = "mixin " + text
end
require_relative "cprepend"

class WithMixin
  include PlainMixin
end
p WithMixin.new.greet("module")

p NativePlain.new.greet("Ruby")
p NativePlain.new.other
p defined?(NativePlain::LIMIT)
p NativePlain::LIMIT
