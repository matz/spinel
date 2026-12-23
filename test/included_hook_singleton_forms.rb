module Tracked
  class << self
    def included(base)
      puts "included in #{base}"
    end
  end
end
module Two
  def Two.included(base) = puts("two in #{base}")
end
class Foo
  include Tracked
  include Two
end
puts "done"
