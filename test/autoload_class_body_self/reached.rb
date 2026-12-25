$log = []

module Declares
  def self.included(base)
    base.extend(Macros)
  end

  module Macros
    def declare(name) = $log << [name, Reached::First.name]
  end
end

module Tracks
  def method_added(name) = $log << [name, Reached::Second.name]
end

class Parent
  def self.declare(name) = $log << [name, Reached::Third.name]
end

module Reached
  autoload :First, File.expand_path("first", __dir__)
  autoload :Second, File.expand_path("second", __dir__)
  autoload :Third, File.expand_path("third", __dir__)

  class ByHook
    include Declares
    declare :hook
  end

  class ByExtend
    extend Tracks
    def added = 1
  end

  class BySuper < Parent
    declare :super
  end
end
