module Kit
  module Base
  end
end

class Options < Hash
  def method_missing(name, *) = Kit.const_get(name)
  def respond_to_missing?(*) = true
end

# (mixers' names that nothing calls)
PLACES = [:prepend, :append]
NOTE = "names cannot include spaces"

class Watcher
  def self.method_added(name) = Kit::Task
end

module Kit
  autoload :Group, File.expand_path("group", __dir__)
  autoload :Task, File.expand_path("task", __dir__)

  module Base
    attr_accessor :options

    class << self
      def included(base) = base.extend(ClassMethods)
    end

    def before = 1
    alias earlier before

    module ClassMethods
      def attr_accessor(*names)
        Kit::Group
        super
      end

      def method_added(name) = Kit::Task

      def prepare = 1
    end

    def after = :after
  end
end
