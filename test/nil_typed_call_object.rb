# A call typed nil (a method whose value is only nil, or one ending in a
# loop) beside an object leaves the slot may-be-nil: reading a method of
# it raises NoMethodError, as in CRuby, rather than reading a field of
# nothing, and converting it raises TypeError rather than calling #to_str
# on nothing.
class Cv
  def initialize(v); @v = v; end
  def x = @v
  def to_str = "s#{@v}"
end

def nothing = nil

def ends_in_loop(n)
  i = 0
  while i < n
    i += 1
  end
end

def try(label)
  yield
rescue NoMethodError, TypeError => e
  p [label, e.class, e.message]
end

try(:nil_method) { o = rand(2) > 5 ? Cv.new(1) : nothing; p o.x }
try(:nil_method_nil) { o = rand(2) > 5 ? Cv.new(1) : nothing; p o.nil? }
try(:loop_method) { o = rand(2) > 5 ? Cv.new(1) : ends_in_loop(2); p o.x }
try(:loop_method_nil) { o = rand(2) > 5 ? Cv.new(1) : ends_in_loop(2); p o.nil? }
try(:object) { o = rand(2) < 5 ? Cv.new(7) : nothing; p o.x }
try(:nil_method_str) { o = rand(2) > 5 ? Cv.new(1) : nothing; p "a" + o }
try(:loop_method_str) { o = rand(2) > 5 ? Cv.new(1) : ends_in_loop(2); p "a" + o }
