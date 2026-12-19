require_relative "base"
class Stamp < Base
  class << self
    def full(s) = "full:#{s}"
    alias short full
  end
end
