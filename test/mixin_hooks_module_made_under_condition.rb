# The included and extended hooks of a module whose header is under a
# condition, nested in another module too, fire on include and extend.
if ARGV.empty?
  module M
    def self.included(base) = p(base)
    def self.extended(base) = p([:ext, base])
    def hi = :hi
  end
end
class K
  include M
end
class J
  extend M
end
module M2
  def self.included(base) = p([:m2, base])
end if ARGV.empty?
class K2
  include M2
end
module Lib
  if ARGV.empty? then module Callbacks
    def self.included(base) = p([:cb, base])
  end end
end
class K3
  include Lib::Callbacks
end
include M
p K.new.hi
