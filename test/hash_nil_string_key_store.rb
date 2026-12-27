# A store under a String key that may be nil, and under a key a block's parameter
# takes, into a Hash an instance variable or a parameter holds. Each case builds
# its own Hash, so that none widens another's.
def pick(f) = f ? 1 : nil
def name(f) = f ? "a" : nil
# a String key: an argument, a local, `store`, a call's answer, `||=`
class Arg
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def put(k) = @h[k] = 2
end
class Loc
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def put(f)
    k = name(f)
    @h[k] = 3
  end
end
class Sto
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def put(k) = @h.store(k, 4)
end
class Ans
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def put(f) = @h[name(f)] = 5
end
class OrW
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def put(k) = @h[k] ||= 6
end
class Bump
  attr_reader :h
  def initialize; @h = Hash.new(0).merge!("k" => 1); end
  def put(k) = @h[k] += 7
end
oarg = Arg.new; oarg.put(name(false)); p oarg.h
oloc = Loc.new; oloc.put(false); p oloc.h
osto = Sto.new; osto.put(nil); p osto.h
oans = Ans.new; oans.put(false); p oans.h
oorw = OrW.new; oorw.put(nil); p oorw.h
obump = Bump.new; obump.put(nil); p obump.h
# a key a yield, a block's call or a Proc's hands the block's parameter
class YStr
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def each1(v) = yield(v)
  def put(v) = each1(v) { |k| @h[k] = 8 }
end
class YInt
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def each1(v) = yield(v)
  def put(v) = each1(v) { |k| @h[k] = 9 }
end
class YTwo
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def pair(v) = yield(v, 10)
  def put(v) = pair(v) { |k, n| @h[k] = n }
end
class BCall
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def with(v, &b) = b.call(v)
  def put(v) = with(v) { |k| @h[k] = 11 }
end
class Prc
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(v)
    set = ->(k) { @h[k] = 12 }
    set.call(v)
  end
end
oystr = YStr.new; oystr.put(nil); p oystr.h
oyint = YInt.new; oyint.put(pick(false)); p oyint.h
oytwo = YTwo.new; oytwo.put(pick(false)); p oytwo.h
obcall = BCall.new; obcall.put(name(false)); p obcall.h
oprc = Prc.new; oprc.put(pick(false)); p oprc.h
def set(h, k) = h[k] = 13
sh = {"k" => 1}
set(sh, name(false))
p sh, sh[nil], sh.key?(nil), sh.keys
sh.each { |k, v| p [k, v] }
# a guard keeps it out
class Guard
  attr_reader :h
  def initialize; @h = {"k" => 1}; end
  def put(k)
    return :none unless k
    @h[k] = 14
  end
end
g = Guard.new
p g.put(name(false)), g.put(name(true)), g.h
