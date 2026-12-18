# A reopened is_a? can answer false for the marker: the local stays boxed,
# and --warn-widen still names the return of t.
FULL_R, FULL = IO.pipe
loop { break if FULL.write_nonblock("x" * 65536, exception: false) == :wait_writable }
class W
  def initialize(io) = @io = io

  def t
    n = @io.write_nonblock("ab", exception: false)
    return 0 if n.is_a?(Symbol)

    n + 1
  end
end

class Symbol
  def is_a?(k) = false
end
begin
  p W.new(FULL).t
rescue NoMethodError => e
  p e.class
end
