# A compact path under Kernel or BasicObject names a constant every bare
# read reaches through Object's ancestors, so the class stays under the body
# it is written in and takes its leaf as its name. Another class of that
# leaf in the same body would be the same class. The compiler refuses the
# program.
# spinel: reject-compact-path: is not supported beside another definition of Helper
module Formatting
  module Kernel::Helper
    def self.call = "kernel helper"
  end

  class Helper
    def call = "formatting helper"
  end
end

puts Kernel::Helper.call
puts Formatting::Helper.new.call
