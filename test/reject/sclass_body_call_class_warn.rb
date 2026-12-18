# A `Class#warn` override is reachable from a `class << self` body (whose
# self is an instance of Class), so bare `warn` there must still be refused.
class Class
  def warn(*a) = puts("class warn #{a.inspect}")
end
class K
  class << self
    warn "hi"
  end
end
