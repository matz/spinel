# A loop over a glob of the source tree that requires each file, as a statement
# of a file's top level, loads the files the glob names when the program is
# compiled, in the order of their names: a class a file defines is known to the
# ones after it. A file of another
# extension or a hidden one is not named, and the loop's file may be one of them.
module Glob
  class Base
    class << self
      attr_accessor :list
      def inherited(k)
        super
        k.list = (list || []).dup
      end
      def add(x) = list << x
    end
    def method_missing(name, *args)
      self.class.respond_to?(name) ? self.class.send(name, *args) : super
    end
    def respond_to_missing?(name, all = false) = self.class.respond_to?(name) || super
  end
end
Dir[File.expand_path("../glob_requires/versions/*.rb", __FILE__)].sort.each { |f| require_relative f }
Dir.glob(File.join(__dir__, "glob_requires", "parts", "p_*.rb")).each do |path|
  require path
end
require_relative "glob_requires/all"
p Glob::V1.list, Glob::V2.list
p Glob::V2.new.list
p Glob::PARTS
p ALL
p require_relative("glob_requires/versions/v1")
