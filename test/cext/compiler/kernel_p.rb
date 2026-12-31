require_relative "kernel_p"

class Item
  def inspect = "<item>\0tail"
end

KernelP.show("a\nb")
KernelP.show([1, nil, false])
KernelP.show(Item.new)
# an inspect that waits for a thread which calls the extension
class Waiting
  def inspect
    Thread.new { KernelP.show(:inner) }.join
    "<waited>"
  end
end
KernelP.show(Waiting.new)
def churn = 2000.times { |i| "x#{i}" * 3 }
def held(depth)
  a = "alpha#{depth}" * 2
  b = ["beta#{depth}", "gamma#{depth}"]
  depth == 0 ? KernelP.repeat(8) : held(depth - 1)
  KernelP.repeat(8)
  churn
  p a, b
end
held(3)
