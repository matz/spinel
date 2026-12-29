# The method_defined? family asked by a name that only the run knows: the
# methods the compiler writes for itself are nobody's, a program's own def is.
class Module
  def held?(name) = method_defined?(name) || private_method_defined?(name)
end
require "date"
class Time
  held?(:to_time)
  def to_time = :as_to_time
end
def later = 1
class Box; end

p Time.at(0).utc.to_time
%w[__enumw_map __enumw_each_cons __enumw_each_entry __enumw_inject0 __int_gcd__1 __int_fdiv__0 later nope].each do |n|
  p [n, Box.held?(n), Time.held?(n)]
end
