require_relative "utils"
module Kit
  class Token < Base
    extend Kit::Utils
    opts b: 2
    fixed :size, 3
  end
end
