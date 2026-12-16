# A compact path under Kernel names Kernel's constant, as in CRuby: a class
# of the same leaf in the body around the header is another class, and a
# bare read of the leaf elsewhere reaches Kernel's through Object's
# ancestors. The compiler used to refuse the program.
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
puts Helper.call
p defined?(Helper), Kernel::Helper.name, Formatting::Helper.name
