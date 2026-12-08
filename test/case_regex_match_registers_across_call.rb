# A method whose only match is a `when /re/` or an `in /re/` keeps its
# caller's match registers, and its own survive a call to a method that
# matches the same way.

class Slate
  def initialize = @history = []
  attr_reader :history

  def method_missing(sym, *)
    case sym
    when /^log_(.*)/
      @history << $1
    when /^wrap_(.*)/
      @history << "wrap_#$1"
      yield
      @history << "unwrap_#$1"
    else
      super
    end
    nil
  end

  def respond_to_missing?(sym, priv = false) = sym.to_s.start_with?("log_", "wrap_") || super
end

def call_named(target, name, &block) = target.send(name, &block)

s = Slate.new
call_named(s, :wrap_outer) { call_named(s, :wrap_inner) { call_named(s, :log_running) } }
p s.history

def inner_when(x)
  case x
  when /^i_(.*)/ then 0
  end
end

def outer_when(x)
  case x
  when /^o_(.*)/
    inner_when("i_inner")
    $1
  end
end

def inner_in(x)
  case x
  in /^i_(.*)/ then 0
  else 1
  end
end

def outer_in(x)
  case x
  in [/^o_(.*)/, Integer]
    inner_in("i_inner")
    $1
  end
end

p outer_when("o_when")
p outer_in(["o_in", 1])
"c_main" =~ /c_(.*)/
inner_when("i_x")
p $1
inner_in("i_y")
p $1

# a yielding method spliced in at its call, whose block calls it again
def wrap(x)
  if x =~ /^w_(.*)/
    r = yield
    [$1, r]
  end
end

p wrap("w_outer") { wrap("w_inner") { 1 } }
"c_main" =~ /c_(.*)/
p wrap("w_x") { 2 }
p $1
# a block's own match is the caller's
def run(x)
  x =~ /^w_(.*)/
  yield
end

p run("w_y") { "b_blk" =~ /b_(.*)/; 3 }
p $1
