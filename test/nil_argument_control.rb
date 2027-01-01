# A nil receiver still evaluates arguments that can leave the call
# without writing anything. Safe navigation skips them.
def control(k, op)
  n = k == 0 ? nil : k
  case op
  when :return then n.clamp((return :early if k == 0; 1..4))
  when :break then [1].map { n.clamp((break :early if k == 0; 1..4)) }
  when :range then n.clamp((1 / k)..4)
  when :compare then n < (1 / k)
  when :safe then n&.clamp((1 / k)..4)
  end
rescue => error
  error.class
end

[:return, :break, :range, :compare, :safe].each do |op|
  p control(ARGV.size, op)
  p control(ARGV.size + 1, op)
end
