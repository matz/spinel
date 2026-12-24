class K
  attr_accessor :t
  def initialize = @t = :a
end
if ARGV.size > 5
  class K; alias_method :initialize, :t; end
end
p K.new.t
