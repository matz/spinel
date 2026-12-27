# A builtin module that the reopened builtin prepends answers ahead of the
# reopening's own undef or word, and a remove_method takes the word's
# method away: the method behind a skipped include is still public.
class Array; undef_method :first; prepend Enumerable; end
class Array; private :min; end
class Array; prepend Enumerable; end
class Array; private :max; remove_method :max; end
module Impl
  def first = :impl
  def min = :impl
  def max = :impl
end
class Y < Array
  include Impl if ARGV.size > 5
end
p((Y.new([7]).first rescue $!.class))
p((Y.new([7]).min rescue $!.class))
p((Y.new([7]).max rescue $!.class))
