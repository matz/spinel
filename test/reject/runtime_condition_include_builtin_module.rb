# spinel: reject-subclass: include of the builtin module Comparable under a condition only the run time decides is not supported
# An include of a builtin module under a condition the run decides answered
# as if it had not run: include? said false, == did not go through <=> and
# clamp raised NoMethodError, where CRuby, the branch having run, answers
# true, true and Base: refused.
class Base
  include Comparable if ARGV.empty?
  def <=>(o) = 0
end
p Base.include?(Comparable)
p Base.new == Base.new
p Base.new.clamp(Base.new, Base.new).class
