# A class or module header whose namespace is a constant holding a value the
# compiler does not resolve to a class or module opens the leaf in whatever
# that value is at run time. Read through the real owner (Widget::HMAC,
# Widget.const_defined?(:HMAC)) it answered as if the header had not run, so
# such a program is refused at the header.
module Other
  class HMAC
    def self.label = "other"
  end
end
module Widget; end
Holder = [Widget, Other][ARGV.size]
module Holder::HMAC
  def self.label = "widget"
end
p Other::HMAC.label
p Holder::HMAC.label
p Widget.const_defined?(:HMAC)
p Widget::HMAC.label
