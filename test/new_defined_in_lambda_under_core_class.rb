# A `def self.new` a lambda makes in a class under a core class (Array, Hash, String, an exception class) answers
# only once the lambda has run, however the lambda is reached; before it, the core class's own construction answers,
# with the call's arguments.
def run(f) = f.call
def id(v) = v

class L < Array; end
ll = -> { class L; def self.new(x) = super(x * 3); end }
p L.new(2)
run(ll)
p L.new(2)
p L.new(1).class

class MyErr < StandardError; end
le = -> { class MyErr; def self.new(m) = super("wrapped #{m}"); end }
p MyErr.new("a").message
[le, 1][0].call
p MyErr.new("a").message

class S < String; end
ls = -> { class S; def self.new(x) = super(x * 2); end }
p S.new("ab")
m = ls
m.call
p S.new("ab")

class HH < Hash; end
lh = -> { class HH; def self.new(*) = super(7); end }
p HH.new[1]
h = { go: lh }
h[:go].call
p HH.new[1]

class HA < Hash; end
la = -> { class HA; def self.new(d) = super(d * 2); end }
p HA.new(5)[:x]
run(la)
p HA.new(5)[:x]

# an initialize of the class's own, called from a method
class AI < Array
  def initialize(n) = super(n, 0)
end
lc = -> { class AI; def self.new(n) = super(n * 2); end }
def mk(n) = AI.new(n)
p mk(1)
mc = lc
mc.call
p mk(1)

class LE < LoadError; end
ld = -> { class LE; def self.new(m) = super("le: #{m}"); end }
p LE.new("x").message
id(ld).call
p LE.new("x").message

# through a local holding the class
class ST < String; end
lf = -> { class ST; def self.new(s) = super(s.upcase); end }
k = ST
p k.new("q")
run(lf)
p k.new("q")
p ST.new("q").class
