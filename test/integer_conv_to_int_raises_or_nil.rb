# spinel: int64
# Kernel#Integer asks to_i when to_int raises or answers nil, and a to_int
# typed Integer does not rule either out: a to_i that answers a Bignum is
# the answer then, and the call still answers to_int's Integer otherwise
class R
  def initialize(f) = @fail = f
  def to_int
    raise "failed" if @fail
    1
  end
  def to_i = 1180591620717411303424
end
class N
  def initialize(f) = @flag = f
  def to_int = @flag ? 1 : nil
  def to_i = 1180591620717411303424
end
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
t { Integer(R.new(true)) }
t { Integer(R.new(false)) }
t { Integer(R.new(true), exception: false) }
t { Integer(N.new(false)) }
t { Integer(N.new(true)) }
t { Integer(N.new(false), exception: false) }
t { Integer(N.new(true)).equal?(1) }
t { case Integer(N.new(true)) when 1 then :one else :other end }
t { [7, 8, 9][Integer(N.new(true))] }
t { (0..Integer(N.new(true))).to_a }
