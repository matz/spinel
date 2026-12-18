# A singleton === on Symbol (`class << Symbol`) can answer false for the marker,
# which then gets past `when Symbol`: the local stays boxed, and --warn-widen
# still names the return of t.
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

class << Symbol
  def ===(o) = false
end
p W.new(FULL).t
