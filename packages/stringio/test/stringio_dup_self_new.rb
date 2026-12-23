require "stringio"
# new(x) in a class method a subclass inherits runs StringIO's initialize
class A < StringIO; def self.o2(x) = new(x); end
class B < A; end
p B.o2(+"abc").string, B.o2(+"abc").class, A.o2(+"d").string
# defined?(super) in a hook calls nothing
class N < StringIO
  def initialize_copy(o); super; @probe = defined?(super); end
  attr_reader :probe
end
p N.new(+"a").dup.probe
