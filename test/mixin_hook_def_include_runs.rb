# A hook that defines a method in its base still compiles where the
# include surely runs: a plain include, one under a condition the compiler
# folds, and a conditional include whose hook defines no method.
module A
  def self.included(base) = base.class_eval { def a1 = :a1 }
end
class K1
  include A
end
p K1.new.a1

class K2
  include A if true
end
p K2.new.a1

class K3
  include A if RUBY_VERSION >= "3.0"
end
p K3.new.a1

module ClassSide
  def cm = :cm
end
module B
  def self.included(base) = base.extend(ClassSide)
end
class K4
  include B if ARGV.empty?
end
p K4.cm

# a top-level include under a condition (into Object), which runs here
module Top
  def self.included(base) = base.class_eval { def top_m = :top }
end
include Top if ARGV.empty?
p Object.new.respond_to?(:top_m, true)
