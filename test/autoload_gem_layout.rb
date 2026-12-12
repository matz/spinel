# A library's entry file registers its autoloads first and defines what the
# autoloaded files build on below them: a base class the file's class
# inherits, a helper module it includes. The file loads once those are
# there.
module AglKit
  autoload :Worker, File.join(__dir__, "autoload_gem_layout", "worker")
  autoload :Report, File.join(__dir__, "autoload_gem_layout", "report")

  class Base
    def initialize(name) = @name = name
    def label = "#{self.class.name}(#{@name})"
  end

  module Helper
    def shout(s) = s.upcase
  end

  VERSION = "1.0"
end

w = AglKit::Worker.new("a")
puts w.label
puts w.run
puts AglKit::Report.new("r").render
p AglKit::Worker.superclass, AglKit::Worker.include?(AglKit::Helper)
