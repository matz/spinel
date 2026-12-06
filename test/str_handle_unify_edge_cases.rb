# Regression cases for canonical String handle representation.

# 1. User-defined compound operator taking a String parameter (local and ivar).
class StrAcc
  attr_reader :buf
  def initialize(s)
    @buf = s
  end
  def +(s)
    s << "!"
    StrAcc.new(@buf + s)
  end
end

class StrAccBox
  attr_reader :acc
  def initialize(s)
    @acc = StrAcc.new(s)
  end
  def add(s)
    @acc += s
  end
end

acc = StrAcc.new(+"hi:")
tmp = +"go"
acc += tmp
p acc.buf
p tmp

box = StrAccBox.new(+"iv:")
tmp2 = +"run"
box.add(tmp2)
p box.acc.buf
p tmp2

# 2. Method#receiver on a String receiver consumed as a String handle.
def recv_mut(s)
  m = s.method(:upcase)
  r = m.receiver
  r << "!"
  r
end

ms = +"abc"
p recv_mut(ms)
p ms

# 3. Boxed object with #to_str into String operations; object without raises TypeError.
class HasToStr
  def initialize(v)
    @v = v
  end
  def to_str
    @v
  end
end

class NoToStr
end

def store_from_poly(arr)
  out = +"init"
  arr.each do |x|
    out.replace(x)
  end
  out
end

p store_from_poly([+"a", HasToStr.new(+"from_to_str")])

def store_bad(arr)
  out = +"init"
  out.replace(arr[1])
  out
rescue TypeError
  "type_error"
end

p store_bad([+"a", NoToStr.new])

# 4. String rest parameter receiving an unresolved missing-method call.
def collect_strs(*xs)
  yield xs
end

def missing_rest_arg
  collect_strs(+"ok") { |xs| xs.length }
  collect_strs(1.no_such_method_xyz) { |xs| xs.length }
rescue NoMethodError
  :no_method
end

p missing_rest_arg

# 5. Exception accessor with Object fallback consumed as a String handle.
class Object
  def path
    +"obj_path"
  end
end

def exc_path_handle(e)
  s = e.path
  s << "!"
  s
end

p exc_path_handle(RuntimeError.new("boom"))

# 6. Multiple assignment into a String attr_accessor from a boxed value.
class Labeled
  attr_accessor :label
  def initialize
    @label = +"start"
  end
end

def assign_attr_masgn(obj, xs)
  obj.label, n = xs[0], 7
  [obj.label, n]
end

lbl = Labeled.new
p assign_attr_masgn(lbl, [+"updated", 99])

# 7. Boxed `when` matcher and custom `self.===` with String subject.
class PrefixMatch
  def initialize(p)
    @p = p
  end
  def ===(s)
    s.start_with?(@p)
  end
end

class ClassPrefix
  def self.===(s)
    s.end_with?("!")
  end
end

def match_str(subj, pat)
  case subj
  when pat
    :pat
  when ClassPrefix
    :cls
  else
    :none
  end
end

pats = [PrefixMatch.new("he"), "other"]
p match_str("hello", pats[0])
p match_str("boom!", pats[0])
p match_str("nope", pats[1])

# 8. Boxed receiver setsockopt arm receiving String handle locals.
class FakeSock
  def setsockopt(level, opt, val)
    [level, opt, val]
  end
end

def call_sockopt(io_or_fake, lvl, opt, val)
  io_or_fake.setsockopt(lvl, opt, val)
end

sock_list = [FakeSock.new, $stdout]
lvl = +"SOL"
opt = +"OPT"
val = +"VAL"
p call_sockopt(sock_list[0], lvl, opt, val)
