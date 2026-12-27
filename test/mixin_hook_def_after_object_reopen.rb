# A top-level include under a condition still compiles after the program
# reopens Object.
class Object
end

module Top
  def self.included(base)
    base.class_eval { def top_hi = :top }
  end
end

include Top if ARGV.empty?
p top_hi
p Object.private_method_defined?(:top_hi) || Object.method_defined?(:top_hi)
