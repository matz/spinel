class Base
  def self.include(mod)
    require_relative "sub"
    super
  end
  include Comparable
  def save = "base save"
end
