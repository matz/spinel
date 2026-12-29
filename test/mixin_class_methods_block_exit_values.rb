# Block-level break and next exits in lowered class_methods-style helpers,
# including exit values with side effects and conditional exits ahead of def.

module Concern
  def class_methods(&blk)
    mod = const_defined?(:ClassMethods, false) ? const_get(:ClassMethods) : const_set(:ClassMethods, Module.new)
    mod.module_eval(&blk)
  end
end

module BreakWithValues
  extend Concern
  class_methods do
    puts :before_break_val
    break (puts :bval1; 1), (puts :bval2; 2)
    puts :wrong_break_val
  end
  puts :after_break_val
end

module NextWithValue
  extend Concern
  class_methods do
    puts :before_next_val
    next (puts :nval1; 123)
    puts :wrong_next_val
  end
  puts :after_next_val
end

module BreakTrueBeforeDef
  extend Concern
  class_methods do
    break if ARGV.empty?
    def hi = :hi
  end
  puts :after_break_true_def
end

module BreakFalseBeforeDef
  extend Concern
  class_methods do
    break unless ARGV.empty?
    def hi = :hi
  end
  puts :after_break_false_def
end

module NextTrueBeforeDef
  extend Concern
  class_methods do
    next if ARGV.empty?
    def hi = :hi
  end
  puts :after_next_true_def
end

module NextFalseBeforeDef
  extend Concern
  class_methods do
    next unless ARGV.empty?
    def hi = :hi
  end
  puts :after_next_false_def
end

module ChainedCondExits
  extend Concern
  class_methods do
    puts :chain_start
    break (puts :chain_b1; 1) unless ARGV.empty?
    puts :chain_mid
    next (puts :chain_n2; 2) if ARGV.empty?
    def skipped = :no
  end
  puts :after_chain
end

module InnerLoopsAndExit
  extend Concern
  class_methods do
    i = 0
    while i < 3
      i += 1
      next if i == 1
      break if i == 3
      puts "w#{i}"
    end
    [10, 20, 30].each do |v|
      next if v == 10
      break if v == 30
      puts "e#{v}"
    end
    def kept = :kept
    break (puts :done_inner; :ok)
    puts :wrong_inner
  end
  puts :after_inner
end

p BreakTrueBeforeDef::ClassMethods.instance_methods
p BreakFalseBeforeDef::ClassMethods.instance_methods
p NextTrueBeforeDef::ClassMethods.instance_methods
p NextFalseBeforeDef::ClassMethods.instance_methods
p ChainedCondExits::ClassMethods.instance_methods
p InnerLoopsAndExit::ClassMethods.instance_methods
