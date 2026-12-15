# A mixin can supply the captured method. An unrelated mixin does not
# postpone NameError until the first call of the Method.
module Empty; end
module Provides
  def badge = :from_module
end
class HasBadge
  include Provides
end
class LacksBadge
  include Empty
end
class Collection
  include Enumerable
end

def capture(x)
  m = x.method(:badge)
  puts :captured
  p m.call
rescue NameError => e
  p [e.class, e.name]
end
capture(HasBadge.new)
capture(LacksBadge.new)
capture(Collection.new)
