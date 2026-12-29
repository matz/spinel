require_relative "loader"
require_relative "kit/base"
require_relative "kit/token"
module Kit
  autoload :Late, File.join(__dir__, "kit/late")
end
