# A yielding method that returns early when no block is given and
# otherwise answers its block's value, inlined at a call without a block
# and at one whose block answers another kind: each call answers its own.
def connect
  return 1 if !block_given?
  r = yield
  r
end
p connect
p connect { "s" }

def connect2
  return 1 if !block_given?
  begin
    yield
  ensure
    nil
  end
end
p connect2
p connect2 { "t" }

class Conn
  def name = "c"
end
def connect3
  c = Conn.new
  return c if !block_given?
  r = yield c
  begin
    r
  ensure
    nil
  end
end
p connect3.name
p connect3 { |k| k.name + "!" }
