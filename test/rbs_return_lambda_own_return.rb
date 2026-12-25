# rbs_inline: enabled
# A lambda's `return` answers the lambda's call: the signature of the method it is written in says nothing of it.
class Held
  # @rbs return: String
  def arrow
    f = -> { return 5 }
    f.call.to_s + "a"
  end

  # @rbs n: Integer
  # @rbs return: String
  def named(n)
    f = lambda { |x| return x + 1 }
    return "none" if n == 0
    f.call(n).to_s
  end

  # @rbs xs: Array[String]
  # @rbs return: String?
  def block(xs)
    xs.each { |x| return x if x.size > 1 }
    nil
  end
end
h = Held.new
p h.arrow, h.named(0), h.named(2), h.block(["a", "bc"]), h.block(["a"])
