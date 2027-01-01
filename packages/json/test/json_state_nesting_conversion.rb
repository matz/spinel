# spinel: not-cruby -- json 2.18.0 keeps a non-Integer's raw bits here; these convert or refuse it as json 3 does.
# JSON::State#max_nesting= and #depth= convert with to_int and refuse a value
# that has none, leaving the setting as it was.
require "json"

class Seven
  def to_int = 7
end

class Wrong
  def to_int = "x"
end

def try
  yield
rescue TypeError => e
  [e.class, e.message]
end

s = JSON::State.new
p s.send(:max_nesting=, 5.9), s.max_nesting
p s.send(:depth=, 3.9), s.depth
p s.method(:max_nesting=).call(Seven.new), s.max_nesting
p s.method(:depth=).call(Seven.new), s.depth

["50", :sym, [1], { a: 1 }, true, Object, Wrong.new, proc { 1 }].each do |v|
  p try { s.send(:max_nesting=, v) }, try { s.send(:depth=, v) }
end
p s.max_nesting, s.depth

# the type known where the call is written
p try { JSON::State.new.max_nesting = "50" }
p try { JSON::State.new.depth = [1] }
