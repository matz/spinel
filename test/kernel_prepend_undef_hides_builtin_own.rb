# A prepended Kernel stands ahead of String's own to_s, so its undef
# takes the method away.
module Kernel; undef_method :to_s; end
class String; prepend Kernel; end
r = begin
  "x".to_s
rescue NoMethodError
  :gone
end
p r
