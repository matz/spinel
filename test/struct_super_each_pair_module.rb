# A super with a block in a Struct's each_pair reaches the module a class above
# includes.
module Walk
  def each_pair
    yield :mod, 0
    :done
  end
end
class Base < Struct.new(:a)
  include Walk
end
class Low < Base
  def each_pair = super { |k, v| yield k, v }
end
p Low.new(1).each_pair { |k, v| p [k, v] }
