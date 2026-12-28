# A remove_method takes the reopened builtin's word away with its method:
# the method behind a skipped include is still public (Enumerable#first).
class Array; private :first; remove_method :first; end
module Impl
  def first = :impl
end
class Y < Array
  include Impl if ARGV.size > 5
end
p Y.method_defined?(:first)
p((Y.new([7]).first rescue $!.class))
