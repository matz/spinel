# An accessor or an alias that the class gets from a program module, or
# writes itself, answers ahead of the reopened builtin's undef. A class-side
# alias does not.
class Array; undef_method :first; undef_method :last; undef_method :min; end
module Reader; attr_reader :first; end
module Impl
  def first = "impl"
  def last = "impl"
  def min = "impl"
end
class Y < Array
  include Reader
  include Impl if ARGV.size > 5
end
class Z < Array
  attr_reader :last
  alias_method :min, :size
  include Impl if ARGV.size > 5
end
class W < Array
  class << self; alias_method :first, :new; end
  include Impl if ARGV.size > 5
end
p Y.method_defined?(:first)
p W.method_defined?(:first)
p((W.new([7]).first rescue $!.class))
p Z.method_defined?(:last)
p Z.new.last
p Z.method_defined?(:min)
p Z.new([1, 2]).min
