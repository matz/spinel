require "stringio"
# defined?(super) in initialize_dup or initialize_clone is "super": Object's is there
class A < StringIO
  def initialize_dup(o); super; @d = defined?(super); end
  def initialize_clone(o, freeze: nil); super; @c = defined?((super)); end
  attr_reader :d, :c
end
x = A.new(+"a")
p x.dup.d, x.clone.c, x.dup.string
class O
  def initialize_dup(o); super; @d = defined?(super); end
  attr_reader :d
end
p O.new.dup.d
