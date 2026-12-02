# A block that leaves by `next v` and ends in `raise`: the yield's value is
# v, also as the receiver of a method the program defines on Object.
class Object
  def tag = "tag:#{inspect}"
end

def m = yield.tag
def label = yield.to_s
def twice(x) = yield(x).tag

p m { next 1 if true; raise "no" }
p m { next 1.5 if true; raise "no" }
p m { next "s" if true; raise "no" }
p m { next [1, 2] if true; raise "no" }
p m { next nil if true; raise "no" }
p label { next 2 if true; raise "no" }
p label { next 2 }
p label { next 1.5 }
p label { next [1] }
p label { next 2**70 }
p twice(3) { |x| next x * 2 if x > 0; raise "neg" }
begin
  p twice(-3) { |x| next x * 2 if x > 0; raise "neg" }
rescue => e
  p e.message
end
