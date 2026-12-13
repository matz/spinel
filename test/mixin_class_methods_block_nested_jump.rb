# A next inside a block of a lowered class_methods body, or a break inside
# a loop of it, ends that block or loop; the module that follows is lowered
# as well.

module Concern
  def class_methods(&blk)
    mod = const_defined?(:ClassMethods, false) ? const_get(:ClassMethods) : const_set(:ClassMethods, Module.new)
    mod.module_eval(&blk)
  end
end

module EachNext
  extend Concern
  class_methods do
    [1, 2].each { |x| next if x == 1; puts x }
    def one = :one
  end
end

module LoopBreak
  extend Concern
  class_methods do
    i = 0
    while true
      i += 1
      break if i > 2
    end
    puts i
    def two = :two
  end
end

module Plain
  extend Concern
  class_methods { def three = :three }
end

p EachNext::ClassMethods.instance_methods, LoopBreak::ClassMethods.instance_methods, Plain::ClassMethods.instance_methods
