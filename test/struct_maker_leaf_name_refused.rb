module A
  class Options < Struct
  end
end
class Options
  def initialize(*a) = (@a = a)
  def show = "plain #{@a.inspect}"
end
R = Options.new(:max, :interval)
puts R.show
