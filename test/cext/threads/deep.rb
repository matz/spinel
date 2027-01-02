require_relative 'cxl_sample'

class CxlDeep
  def step = CxlSample.step(self)
end
def cxl_down = CxlSample.callback { cxl_down }
class CxlEq
  def to_str = "x"
  def ==(_) = CxlSample.str_equal("x", self)
end
class CxlWait
  def step
    CxlSample.wait_one(1)
    CxlSample.step(self)
  end
end
class CxlCopy
  def initialize_copy(_) = CxlSample.copy(self)
end
def rescued
  yield
rescue SystemStackError => e
  p e.class
end
# one handler frame more, so the stack fills at the other kind of frame too
def shifted
  rescued { yield }
rescue ArgumentError
  p :unexpected
end

rescued { CxlDeep.new.step }
shifted { CxlDeep.new.step }
rescued { cxl_down }
shifted { cxl_down }
rescued { CxlSample.str_equal("x", CxlEq.new) }
shifted { CxlSample.str_equal("x", CxlEq.new) }
rescued { CxlSample.copy(CxlCopy.new) }
shifted { CxlSample.copy(CxlCopy.new) }
rescued { CxlWait.new.step }
shifted { CxlWait.new.step }
Thread.new { rescued { CxlDeep.new.step } }.join
Fiber.new { rescued { cxl_down } }.resume
p CxlSample.callback { |n| n }
p Thread.new { CxlSample.serialized }.value
