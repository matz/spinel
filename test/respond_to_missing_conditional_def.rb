class W; end
w = W.new
class W
  def respond_to_missing?(n, p = false) = n == :late
end
if ARGV.empty?
  class W
    def respond_to_missing?(n, p = false) = n == :cond
  end
end
p w.respond_to?(:cond)
