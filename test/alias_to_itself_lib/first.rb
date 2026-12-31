class Redefined
  class << self
    # the file below is loaded in a method, and by a name known when it runs
    def load_other(name) = require(name)
    def path(name) = [:first, name]
    alias_method :path, :path
    def named = :named
    alias named named
  end
  def v = :v
  def self.setup
    require_relative "second"
  end
end
