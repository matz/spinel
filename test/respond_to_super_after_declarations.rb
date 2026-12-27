# super from NilClass's and MatchData's own respond_to? keeps what the
# program declares about a builtin's method: undef, private, public again.
class Object
  private :frozen?
end
module Quiet
  private
  def nil? = true
end
class NilClass
  undef_method :to_a
  undef to_h
  def respond_to?(n, all = false) = super
end
class MatchData
  include Quiet
  private :captures, :pre_match
  public :pre_match
  protected :post_match
  def respond_to?(n, all = false) = super
end

x = [nil, 1][ARGV.size]
p x.respond_to?(:to_a), x.respond_to?(:to_h), x.respond_to?(:to_s)
p nil.respond_to?(:frozen?), nil.respond_to?(:frozen?, true)

m = "a".match(/a/)
y = [m, 1][ARGV.size]
%i[captures pre_match post_match nil? frozen? to_a].each do |n|
  p [n, m.respond_to?(n), y.respond_to?(n, true)]
end
