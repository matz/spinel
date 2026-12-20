require_relative "alias_unplaced_req_wrap"

class MyDate
  def plus_with_extra(other)
    other.is_a?(Array) ? plus_without_extra(other[0] * 10) : plus_without_extra(other)
  end
  alias_method :plus_without_extra, :+
  alias_method :+, :plus_with_extra
end

class MyDateTime < MyDate
  class << self
    def rfc2822(s)
      "dt:#{s}"
    end
    alias rfc822 rfc2822
  end
end
