class X; end

class Y
  def to_proc = proc { raise StopIteration }
end

class Z < X; end

class Holder
  def initialize
    @o = X.new
  end

  def from_ivar = loop(&@o)
end

S = Struct.new(:a)
O = X.new

def mk = X.new

def go(q) = loop(&q)

def try
  yield
rescue TypeError => e
  puts e.message
end

try { loop(&X.new) }
try { loop(&O) }
try { loop(&mk) }
try { loop(&Z.new) }
try { loop(&S.new(1)) }
try { loop(&Object.new) }
try { Holder.new.from_ivar }
try { go(X.new) }
p go(Y.new)
p loop(&Y.new)
