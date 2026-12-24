module A
  class Options < Struct
  end
end
class Options
  def initialize(*a) = (@a = a)
end
R = Options.new(:max, :interval)
p R.class
p R.is_a?(Options)
