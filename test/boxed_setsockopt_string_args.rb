# Boxed receiver setsockopt arm receiving String handle locals.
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
