# An unrelated class defining a void/nil-returning method of the same name
# must not discard the return value of a builtin or native method call.
require "strscan"

class Unused
  def first = nil
  def fetch(k) = nil
  def peek_byte
    string.getbyte(pos)
  end
end

# Make Unused's methods reachable too (tests boxed/poly dispatch sites).
Unused.new.first if ARGV.size > 5
Unused.new.fetch(:a) if ARGV.size > 5
Unused.new.peek_byte if ARGV.size > 5

TOKENS = Array.new(150)
TOKENS["/".ord] = :SLASH

# 1. Array#first
a = [47, "s"]
x = a.first
p TOKENS[x]

# 2. Hash#fetch
h = { a: 47, b: "s" }
y = h.fetch(:a)
p TOKENS[y]

# 3. StringScanner#peek_byte (iv initialized to nil then assigned StringScanner)
class Sc
  def initialize
    @scanner = nil
  end

  def scan_setup(str)
    @scanner = StringScanner.new(str)
  end

  def scan
    next_byte = @scanner.peek_byte
    TOKENS[next_byte]
  end
end

sc = Sc.new
sc.scan_setup("/foo")
p sc.scan

# 4. Boxed/poly receivers holding Array or StringScanner
ba = ARGV.size > 5 ? "hello" : [47, "s"]
bx = ba.first
p TOKENS[bx]

bs = ARGV.size > 5 ? "hello" : StringScanner.new("/foo")
bn = bs.peek_byte
p TOKENS[bn]

# 5. Genuinely void user methods in oint, tail, interpolation, and poly-void tail positions
class VoidBase
  def blank = nil
  def die = MissingVoidConst.call
end

class VoidSub < VoidBase
  def die = MissingVoidConst2.call
end

def pick_direct(flag)
  return 1 if flag
  VoidBase.new.die
end

def pick_poly(obj, flag)
  return 2 if flag
  obj.die
end

def interp_void
  "v=#{VoidBase.new.die}"
end

p VoidBase.new.blank
begin
  n = VoidBase.new.blank
  TOKENS[n]
rescue TypeError => e
  p e.class
end

p pick_direct(true)
begin
  pick_direct(false)
rescue NameError => e
  p e.class
end

pv = [VoidBase.new, "x"][0]
p pick_poly(pv, true)
begin
  pick_poly(pv, false)
rescue NameError => e
  p e.class
end

pv2 = ARGV.size > 5 ? VoidSub.new : VoidBase.new
p pick_poly(pv2, true)

begin
  interp_void
rescue NameError => e
  p e.class
end
