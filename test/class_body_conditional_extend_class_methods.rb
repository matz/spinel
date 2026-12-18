# An extend in a class or module body that only the run decides: the
# module's methods answer on the class where it ran, and raise
# NoMethodError where it did not. A `class_methods { }` helper (a method
# that const_sets a module and module_evals its block into it) makes the
# module where the extend ran.
module Greet
  def hi = :hi
end
class Taken
  extend Greet if ARGV.empty?
  p hi
end
p Taken.hi
module TakenMod
  extend Greet unless ARGV.any?
end
p TakenMod.hi
class Skipped
  extend Greet if ARGV.size > 3
end
begin
  Skipped.hi
rescue NoMethodError => e
  p e.message
end

module Concern
  def class_methods(&blk)
    mod = const_defined?(:ClassMethods, false) ? const_get(:ClassMethods) : const_set(:ClassMethods, Module.new)
    mod.module_eval(&blk)
  end
end
module Plain
  extend Concern if ARGV.empty?
  class_methods { def three = :three }
end
p Plain::ClassMethods.instance_methods
module Block
  unless ARGV.any? then extend Concern end
  class_methods { def four = :four }
end
p Block::ClassMethods.instance_methods
