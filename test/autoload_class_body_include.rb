# A class body that includes, extends or inherits an autoloaded constant
# uses it where the body runs: the file loads before the class statement.
module AcbiLib
  autoload :Helpers, File.join(__dir__, "autoload_class_body_include", "helpers")
  autoload :Finders, File.join(__dir__, "autoload_class_body_include", "finders")
  autoload :Root, File.join(__dir__, "autoload_class_body_include", "root")

  SEP = "-"

  class Base
    include Helpers
    extend Finders
  end

  class Leaf < Root
  end
end

p AcbiLib::Base.new.join("a", "b")
p AcbiLib::Base.find(3)
p AcbiLib::Base.ancestors.include?(AcbiLib::Helpers)
p AcbiLib::Leaf.new.root?, AcbiLib::Leaf.superclass
