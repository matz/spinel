# An included (and a prepended) hook that extends its includer: a method body
# that may run before a class body's method_defined? guard, which mixes
# nothing into the guarded class's instance methods
module Renames
  module Extension
    def renamed(name) = (@renamed ||= []) << name
    def renames = @renamed || []
  end
  def self.included(base) = base.extend(Extension)
end

module Tracks
  module ClassMethods
    def tracked = :tracked
  end
  def self.prepended(base)
    base.extend ClassMethods
  end
end

class Settings
  include Renames
  prepend Tracks
  renamed :color
end

class Table < Hash
  alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)
  alias_method :regular_reader, :[] unless method_defined?(:regular_reader)

  def store_name(k, v)
    regular_writer(k.to_s, v)
  end

  def fetch_name(k) = regular_reader(k.to_s)
end

t = Table.new
t.store_name(:a, 1)
t.store_name("b", 2)
p t.fetch_name(:a)
p t.fetch_name(:b)
p t.size
p Settings.renames
p Settings.tracked
p Table.method_defined?(:regular_writer)
