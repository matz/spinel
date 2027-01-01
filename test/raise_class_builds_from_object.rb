# `raise K, x` builds K from x as `K.new(x)` does, so x's class is one that the
# parameter of K's initialize may hold. It was not counted: where the program's
# `K.new` calls gave objects of other classes, a method of the parameter raised
# NoMethodError for x.
class Row; def title = "Row"; end
class Form; def title = "Form"; end
class Other; def title = "Other"; end
class Kept; def title = "Kept"; end
class Sent; def title = "Sent"; end
class Listed; def title = "Listed"; end
class Passed; def title = "Passed"; end
class Fibered; def title = "Fibered"; end

class Invalid < StandardError
  attr_reader :thing
  def initialize(thing, more = nil)
    @thing = thing
    super("#{thing.title} is invalid")
  end
end
class Sub < Invalid; end

def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
def up(k, o) = raise(k, o)

Invalid.new(Row.new)
try { raise Invalid, Form.new }
try { raise Sub, Form.new, cause: nil }
try { raise Invalid, Form.new, caller }
k = [Invalid, Sub][1]
try { raise k, Other.new }
try { Kernel.raise Invalid, Sent.new }
args = [Invalid, Listed.new]
try { raise(*args) }
try { up(Invalid, Passed.new) }
try { up(Sub, Passed.new) }
begin
  raise Invalid, Kept.new
rescue Invalid => e
  puts e.thing.title
end
f = Fiber.new do
  Fiber.yield 1
rescue => e
  puts "in the fiber: #{e.message}"
end
f.resume
f.raise(Invalid, Fibered.new)
