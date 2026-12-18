# The same with `def self.===` in a Symbol reopening.
FULL_R, FULL = IO.pipe
loop { break if FULL.write_nonblock("x" * 65536, exception: false) == :wait_writable }
class W
  def initialize(io) = @io = io

  def t
    n = @io.write_nonblock("ab", exception: false)
    case n
    when Symbol then return 0
    end
    n
  end
end

class Symbol
  def self.===(o) = false
end
p W.new(FULL).t
