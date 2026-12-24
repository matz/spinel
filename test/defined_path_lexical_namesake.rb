module A
  module Lib
    Coder = 1
  end
end
module Lib
  def self.x = 1
end
module A
  p defined?(Lib::Coder)
  p(defined?(Lib::Coder) ? Lib::Coder : :none)
end
