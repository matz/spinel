# A class or module header whose namespace is a constant holding a value the
# compiler does not resolve to a class or module opens the leaf in whatever
# that value is at run time. It is refused at the header: opened elsewhere it
# answered for another constant (a class of another namespace with the same
# leaf was reopened, and a read through the real owner raised NameError).
module Other
  class HMAC
    def self.label = "other"
  end
end
module Widget; end
Holder = [Widget].first
module Holder::HMAC
  def self.label = "widget"
end
p Other::HMAC.label
p Holder::HMAC.label
p Widget.const_defined?(:HMAC)
p Widget::HMAC.label
