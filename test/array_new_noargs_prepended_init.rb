$log = []
module Fwd
  def initialize(*a, &b)
    $log << :f
    super(*a, &b)
  end
end
class Array; prepend Fwd; end
r = Array.new
p r
p $log
