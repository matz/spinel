require_relative "tag_caller"
require_relative "earlier_label"
require_relative "later_label"
class McfHost
  include McfCaller
  include McfEarlier
  include McfLater
end
