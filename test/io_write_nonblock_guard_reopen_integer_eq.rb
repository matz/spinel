# `Integer === n` answering false for an Integer: a guard that leaves on
# `unless Integer === n` must not narrow, and --warn-widen names the return of t.
FULL_R, FULL = IO.pipe
loop { break if FULL.write_nonblock("x" * 65536, exception: false) == :wait_writable }
class W
  def initialize(io) = @io = io

  def t
    n = @io.write_nonblock("ab", exception: false)
    return :other unless Integer === n

    n + 1
  end
end

class << Integer
  def ===(o) = false
end
p W.new(FULL).t
