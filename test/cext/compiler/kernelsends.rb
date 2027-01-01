require_relative "kernelsends"

class Custom
  private def Integer(value)
    block_given? ? yield(value) : "mine #{value}"
  end
  def format(pattern, value) = [pattern, value]
end

[nil, 3, :a, "x", [1], Kernel, String, Custom.new].each do |receiver|
  p KernelSends.convert(receiver, "12")
  p KernelSends.render(receiver, "%03d", 7)
end

p KernelSends.with_block(Custom.new, "yielded")

begin
  KernelSends.convert(1, "x")
rescue ArgumentError => e
  puts e.message
end
