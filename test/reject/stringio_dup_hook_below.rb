# A parent's initialize_dup whose super is to reach the child's initialize_copy
require "stringio"

class Base < StringIO
  def initialize_dup(other) = super
end
class Own < Base
  def initialize_copy(other) = super
end
p Own.new(+"abc").dup.class
