require_relative "sample"
module Sample
  class Point
    attr_reader :x
    def initialize(x:) = @x = x
  end
end
p Sample.utf8, Sample.format_int(7), Sample.kernel, Sample.frozen(+"a").frozen?, Sample.point({ x: 3 }).x
p Sample.format_value("word"), Sample.format_value(42), Sample.sized
p Sample.integer_class
