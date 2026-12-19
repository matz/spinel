# block_given? runs nothing: an && of it and an is_a? decided false leaves the arm out
class D
  def initialize(s) = @s = s
  def value = @s
  def -(o) = D.new(@s - o)
  def self.sub(r, d)
    if block_given? && r.is_a?(Integer)
      r - d.value
    else
      new(1)
    end
  end
end
p D.sub(/x/, "").value
