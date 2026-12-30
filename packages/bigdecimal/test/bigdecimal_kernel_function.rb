# BigDecimal() is a module function of Kernel.
require "bigdecimal"
p Kernel.BigDecimal("1.5"), BigDecimal("2")
p Kernel.send(:BigDecimal, "1.25")
p Kernel.public_send(:BigDecimal, "3")
p Kernel.respond_to?(:BigDecimal)
class Holder
  def value = BigDecimal("4.5")
end
p Holder.new.value, method(:BigDecimal).call("6"), %w[1 2.5].map(&method(:BigDecimal)).sum
begin
  5.BigDecimal("1")
rescue NoMethodError => e
  puts e.message
end
