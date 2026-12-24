class F
  def class = :fake
end
x = ARGV.size == 0 ? F.new : 3
p x.class
y = [F.new, "s"][ARGV.size]
p y.class
