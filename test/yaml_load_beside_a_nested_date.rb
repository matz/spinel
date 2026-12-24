# Psych reads ::Date: a T::Date mixed into a program's class is not it.
require "yaml"

module T
  module Date
  end

  module All
    def self.included(base) = base.class_eval { include T::Date }
  end
end

class C
  include T::All
end

p YAML.load("a: 1")
p C.include?(T::Date)
