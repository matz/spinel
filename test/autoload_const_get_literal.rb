# `const_get(:Other)` names one constant: the statement that calls it does
# not load another autoload's file, which includes a module defined below.
module AcgLib
  module Base
  end

  autoload :Group, File.join(__dir__, "autoload_const_get_literal", "group")

  Other = "other"

  def self.other = const_get(:Other)

  puts other

  module Base
    def self.included(base) = base.extend(ClassMethods)

    module ClassMethods
      def prepare = "prepared"
    end
  end
end

puts AcgLib::Group.prepare
