class R
  def show(x) = "plain #{x}"
  def self.make_fancy! = define_method(:show) { |x| "fancy #{x}" }
end
p R.new.show(1)
R.make_fancy!
p R.new.show(2)
