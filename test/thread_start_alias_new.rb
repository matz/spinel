class Thread
  def initialize = @unused = 1
  def self.new = :own_new
end

class << Thread
  alias_method :start, :new
end

p Thread.start
p Thread.fork { :ok }.value
