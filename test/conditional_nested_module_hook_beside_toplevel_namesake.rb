# A module defined under a run-time condition inside another module,
# included by its full path, runs its own included hook even when a
# top-level module of the same name has one too.

module Ext
  def self.included(base) = puts("top #{base}")
end

module Outer
  if ARGV.empty? then module Ext
    def self.included(base) = puts("outer #{base}")
    def hi = :hi
  end end

  module Mod
    def self.included(base) = puts("mod #{base}")
  end if ARGV.empty?

  class Inner
    include Outer::Ext
  end

  class Other
    include Outer::Mod
  end
end

module Mod
  def self.included(base) = puts("top mod #{base}")
end

p Outer::Inner.ancestors
p Outer::Inner.new.hi
p Outer::Other.include?(Outer::Mod)
p Outer::Other.include?(Mod)
