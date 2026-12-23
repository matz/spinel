# Proc#<< and #>> on a Proc read out of a container refused an operand
# that is no Proc with NoMethodError, where CRuby converts a Method or a
# curry as `&x` would and raises TypeError for anything else. Proc.new
# without a block was NoMethodError instead of CRuby's ArgumentError, and
# Proc.new(&m) with a Method built a fresh proc that yielded to nothing,
# nil, instead of the Method's lambda. Proc#to_s is a BINARY String.
def t; yield; rescue Exception => e; "#{e.class}: #{e.message[0, 60]}"; end
up = proc { |s| s.upcase }
boxed = -> { proc { |s| s.upcase } }.call
nc = Object.new
p t { up << nc }, t { up >> nc }, t { boxed << nc }, t { boxed >> nc }, t { boxed.send(:<<, nc) }
p t { (boxed << :sym).call("a") }, t { (boxed >> 1).call("a") }
def twice(s) = s * 2
p (boxed << method(:twice)).call("ab"), (boxed >> method(:twice)).call("ab")
p (up << method(:twice)).call("ab"), (up >> method(:twice)).call("ab")
p t { Proc.new }, t { Proc.new(1) }, t { Proc.new.call }
def five = 5
m = method(:five)
passed = Proc.new(&m)
p passed.call, passed.lambda?, passed.arity
prc = Proc.new(&passed)
p prc.equal?(passed), prc.call
sm = "hello".method(:size)
p Proc.new(&sm).call, Proc.new(&sm).lambda?
held = [sm, 1].first
p t { Proc.new(&held).call }, t { Proc.new(&[nil, 1].first) }
p proc { 1 }.to_s.encoding, -> { 1 }.to_s.encoding, Proc.new { 1 }.inspect.encoding, :upcase.to_proc.to_s.encoding
p "#{proc { 1 }}".encoding
p proc { 1 }.to_s.sub(/0x\h+/, "0x..").sub(%r{ \S+:\d+}, " file:line"), (-> { 1 }).to_s.sub(/0x\h+/, "0x..").sub(%r{ \S+:\d+}, " file:line")
