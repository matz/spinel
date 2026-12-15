class Failed < StandardError; end
class Report; end
module Asserts
  attr_accessor :assertions
  def assert(test, msg = nil)
    self.assertions += 1
    unless test
      msg ||= "Expected to be truthy."
      msg = msg.call if Proc === msg
      raise Failed, msg
    end
    true
  end
end
class Base
  include Asserts
  def initialize = @assertions = 0
end
class Mine < Base
  #: (bool) -> Report
  def find(ok)
    if ok
      Report.new
    else
      assert(false, "none")
    end
  end
end
class Other < Base; end
p Mine.new.find(true).class
