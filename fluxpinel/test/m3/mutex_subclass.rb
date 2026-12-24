# a subclass of Mutex
class M < Mutex; attr_reader :v; def initialize(v = 3); super(); @v = v; end; end
m = M.new(4); p m.class, m.v, m.locked?, m.synchronize { m.locked? }, m.lock.equal?(m), m.owned?, m.try_lock, m.unlock.equal?(m), (m.unlock rescue $!.class), m.is_a?(Mutex)
class M2 < Mutex; def synchronize = super { [:in, yield] }; end
p M2.new.synchronize { 1 }, M2.new.inspect =~ /\A#<M2:0x/ ? 1 : M2.new.inspect
c = ConditionVariable.new; q = M.new; r = []; t = Thread.new { q.synchronize { c.wait(q); r << 1 } }; Thread.pass until t.stop?; q.synchronize { c.signal }; t.join; p r
begin; class M3 < Mutex; end; m3 = M3.new; m3.lock; m3.lock; rescue ThreadError => e; p e.message; end
