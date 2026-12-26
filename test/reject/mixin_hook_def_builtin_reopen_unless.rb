# The same in a reopened builtin class, under `unless`.
module Loud
  def self.included(base)
    base.class_eval { def shout = to_s.upcase }
  end
end
class Hash
  include Loud unless ARGV.empty?
end
puts({}.respond_to?(:shout) ? "has" : "none")
