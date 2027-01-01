# a method_added hook sees `alias_method :m, :m`
class Hooked
  def self.method_added(name) = (@added ||= []) << name
  def m = 1
  alias_method :m, :m
  p @added
end

class A
  def self.singleton_method_added(name) = (@seen ||= []) << name
  class << self
    def m = 1
    alias_method :m, :m
  end
  p @seen
end

# the hook is an alias made by a sent alias_method
class Sent
  def self.record(name) = p(name)
  singleton_class.send(:alias_method, :method_added, :record)
  def m = 1
  alias_method :m, :m
end
