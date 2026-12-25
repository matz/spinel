# const_defined? with the inherit flag, on a receiver written as a path
module Outer
  LIMIT = 1
  class Base
    INHERITED = 1
    class Error < StandardError; end
  end
  module Mixed
    MIXED = 1
  end
  class Inner < Base
    include Mixed
    OWN = 2
    class Error2 < StandardError; end
    module Deep
      LEAF = 3
    end
  end
  module Tools
    HAMMER = 1
  end
end

# own names
p Outer::Inner.const_defined?(:OWN, false)
p Outer::Inner.const_defined?(:OWN, true)
p Outer::Inner.const_defined?(:Error2, false)
p Outer::Inner.const_defined?("OWN", false)
p Outer::Tools.const_defined?(:HAMMER, false)
p Outer::Inner::Deep.const_defined?(:LEAF, false)
p ::Outer::Inner.const_defined?(:OWN, false)
p ::Outer.const_defined?(:LIMIT, false)

# inherited and mixed-in names count only with the flag
p Outer::Inner.const_defined?(:INHERITED, false)
p Outer::Inner.const_defined?(:INHERITED, true)
p Outer::Inner.const_defined?(:Error, false)
p Outer::Inner.const_defined?(:Error, true)
p Outer::Inner.const_defined?(:MIXED, false)
p Outer::Inner.const_defined?(:MIXED, true)

# the enclosing module's names are not the receiver's, Object's are inherited
p Outer::Inner.const_defined?(:LIMIT, false)
p Outer::Inner.const_defined?(:LIMIT, true)
p Outer::Inner.const_defined?(:String, false)
p Outer::Inner.const_defined?(:String, true)
p Outer::Inner.const_defined?(:Missing, false)
p Outer::Inner.const_defined?(:Missing, true)
p Outer::Inner.const_defined?(:Error, nil)

# a qualified name
p Outer::Inner.const_defined?("Deep::LEAF", false)
p Outer::Inner.const_defined?("Deep::NONE", false)

# a flag known at run time
[true, false].each do |inherit|
  p Outer::Inner.const_defined?(:INHERITED, inherit)
  p Outer::Inner.const_defined?(:OWN, inherit)
end

# a top-level builtin's path
p ::File.const_defined?(:SEPARATOR, false)
p ::File.const_defined?(:RDONLY, false)
p ::File.const_defined?(:RDONLY, true)

# a flag with an effect
def flag
  puts "flag"
  false
end
p Outer::Inner.const_defined?(:INHERITED, flag)

# a wrong name, and a path that names nothing
begin
  Outer::Inner.const_defined?(:lower, false)
rescue NameError => e
  puts e.message
end
begin
  Outer::Nowhere.const_defined?(:OWN, false)
rescue NameError => e
  puts e.message
end

# as a condition
puts "cond" if Outer::Inner.const_defined?(:OWN, false)
puts "unless" unless Outer::Inner.const_defined?(:LIMIT, false)
