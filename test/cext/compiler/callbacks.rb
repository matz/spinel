require_relative "callbacks"
class Down
  def initialize(&leave) = @leave = leave
  def again(n) = Callbacks.deep(self, n)
  def leave = @leave.call
end

p Callbacks.caught(1) { |v| Callbacks.deep(Down.new { raise "deep #{v}" }, 3) }
p catch(:out) { Callbacks.deep(Down.new { throw :out, :left }, 3) }
p Callbacks.pass(2) { |v| break v }
p Callbacks.deep(Down.new { :bottom }, 600)
