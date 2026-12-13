# A break or a next at the level of the block of a class_methods-style
# helper ends the block, and the module body goes on after the call.

module Concern
  def class_methods(&blk)
    mod = const_defined?(:ClassMethods, false) ? const_get(:ClassMethods) : const_set(:ClassMethods, Module.new)
    mod.module_eval(&blk)
  end
end

module BreakTarget
  extend Concern
  class_methods { break; puts :wrong }
  puts :after_break
end

module NextTarget
  extend Concern
  class_methods { next; puts :wrong }
  puts :after_next
end

module CutTarget
  extend Concern
  class_methods do
    puts :kept
    next if ARGV.empty?
    puts :gone
  end
  puts :after_cut
end

module SkipTarget
  extend Concern
  class_methods do
    break if ARGV.size > 5
    def hi = :hi
  end
  puts :after_skip
end

puts SkipTarget::ClassMethods.instance_methods.inspect
puts BreakTarget.const_defined?(:ClassMethods)
