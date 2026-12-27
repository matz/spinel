# A gem that opens an autoload with a literal path, and loads the file
# with require_relative first. The file opens the module again.
module Autoloadgem
  autoload :ResultType, "autoloadgem/result_type"
end

require_relative "autoloadgem/server"
