module Widget; end
Holder = [Widget].first
module Holder::HMAC
  def self.label = "widget"
end
p Widget.constants
p Widget.constants.include?(:HMAC)
