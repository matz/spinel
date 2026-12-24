class Object; private def top = "t"; end
module Mx; def top = "mx"; end
class Inc; include Mx; end
class Other; end
[Inc.new, Other, 3].each { |x| begin; puts x.top; rescue NoMethodError; puts "NoMethodError"; end }
