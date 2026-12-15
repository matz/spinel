# A nil slot of a Random renders as nil does, a boxed nil's Thread#value
# raises NoMethodError with an empty args list, and a call with arguments
# on a cleared Fiber or IO slot runs its arguments before NoMethodError.
class Holder
  def initialize
    @r = Random.new(1)
    @f = Fiber.new { |x| x }
    @io = $stdout
  end

  def clear
    @r = nil
    @f = nil
    @io = nil
  end

  def r_inspect = @r.inspect
  def r_to_s = @r.to_s
  def r_size = @r.inspect.bytesize
  def f_resume = @f.resume((puts "fiber arg"; 1))
  def io_write = @io.write((puts "io arg"; "x"))
  def r_rand = @r.rand(1)
  def io_puts = @io.puts("x")
end

h = Holder.new
p h.r_to_s.start_with?("#<Random:")
h.clear
p h.r_inspect
p h.r_to_s
p h.r_size
p h.r_to_s.frozen?
%i[r_rand io_puts].each do |m|
  h.public_send(m)
rescue NoMethodError => e
  p e.message
end
begin
  h.f_resume
rescue NoMethodError => e
  p e.message
end
begin
  h.io_write
rescue NoMethodError => e
  p e.message
end

t = [nil, Thread.new { 1 }][0]
begin
  t.value
rescue NoMethodError => e
  p e.message
  p e.args
end
