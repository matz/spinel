FLAG = ARGV.empty?
class B
  def m = "b0"
  if FLAG
    def m = "b1"
  end
  alias_method :old, :m
  if FLAG
    def m = old + "+b2"
  end
end
p B.new.m
