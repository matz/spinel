# Compiled with --defer-refusals:
# 1. A poly `call(*args, tail, k: 1)` retaining a runtime splat alongside a
#    user class whose `call(*args, **kw)` gathers must still refuse through
#    `cplan_poly_arms().splat_refuse == 2`.
# 2. A forwarded block helper (`Fiber.blocking(&blk)`) called first with a
#    block and then without one must not serve a stale memoized `CP_NONE`
#    from `cplan_refuse` on the second call.
# Without the flag the program is refused.
# spinel: defer-refusals: 3:start true true after
class GatherCall
  def call(*args, **kw) = args.size + kw.size
end

class FiberFwd
  def initialize(&blk)
    Fiber.blocking(&blk)
  end
end

puts "start"
begin
  args = [1, 2]
  args << 3 if ARGV.size > 99
  fn = ARGV.size > 99 ? GatherCall.new : ->(*a, **k) { a.size + k.size }
  fn.call(*args, 99, k: 1)
rescue NotImplementedError => e
  puts e.message.include?("a splat before other arguments")
end
FiberFwd.new { 1 }
begin
  FiberFwd.new
rescue NotImplementedError => e
  puts e.message.include?("'blocking'")
end
puts "after"
proc { "a" }.ruby2_keywords
puts "not reached"
