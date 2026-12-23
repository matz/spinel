module Concern3
  def cm5(&b) = nil
end
module G3
  extend Concern3
  cm5 { def a5 = 1 }
end
module Concern3
  def cm5(&b) = b.call
end
class E; include G3; end
p E.new.respond_to?(:a5)
