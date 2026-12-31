# a &block passed on to Thread.handle_interrupt runs as the block does
def named(&block) = Thread.handle_interrupt(Object => :never, &block)
def anon(&) = Thread.handle_interrupt(Object => :never, &)

def captured(m)
  r = []
  named { r << m; m += "!" }
  anon { r << m }
  [r, m]
end
p captured("a")
p [named { break :b }, anon { next :n }]
def returned = (named { return :named }; :no)
def returned_anon = (anon { return :anon }; :no)
p [returned, returned_anon]
p [named { |x| x }, anon { |x, y| [x, y] }, named { |*z| z }]

pr = proc { |x| [:pr, x] }
def hm(x) = [:hm, x]
p Thread.handle_interrupt(Object => :never, &pr)
p Thread.handle_interrupt(Object => :never, &method(:hm))

def blockless
  yield
rescue ArgumentError => e
  e.message
end
p blockless { named }
p blockless { Thread.handle_interrupt(Object => :never) }

got = []
th = Thread.new do
  named { Thread.current.raise(RuntimeError, "later"); got << Thread.pending_interrupt? }
  got << :not_here
rescue => e
  got << e.message
end
th.join
p got
