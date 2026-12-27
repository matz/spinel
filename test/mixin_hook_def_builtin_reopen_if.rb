# A hook that defines a method in a reopened builtin class, for an include
# under a plain `if` or `unless`: the method is there only when the include
# ran.
module Loud
  def self.included(base)
    base.class_eval { def shout = to_s.upcase }
  end
end

class Hash
  include Loud if ARGV.any?
end

class Array
  include Loud unless ARGV.any?
end

begin
  puts({}.shout)
rescue NoMethodError
  puts "Hash: NoMethodError"
end
p Hash.method_defined?(:shout)
p [:a].shout
p Array.method_defined?(:shout)
p [].respond_to?(:shout)
