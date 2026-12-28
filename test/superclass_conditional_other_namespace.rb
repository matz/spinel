# `class Kid < Base` where M's Base is registered or opened under a condition, and another module has a Base of its own,
# which no scope of the header looks into: M's Base is the superclass, or the read raises NameError. It was refused as
# a class chosen at run time.
module N
  class Base
    def hi = "N::Base"
  end
end

module M
  autoload :Base, File.expand_path("superclass_conditional_other_namespace/base", __dir__) if ARGV.empty?
  class Kid < Base
  end
end
p M::Kid.new.hi, M::Kid.superclass, N::Base.new.hi

module Opened
  if ARGV.empty?
    class Base
      def hi = "Opened::Base"
    end
  end
  class Kid < Base
  end
  class In
    class Kid < Base
    end
    p Kid.new.hi, Kid.superclass
  end
end
p Opened::Kid.new.hi, Opened::Kid.superclass

module Never
  autoload :Late, File.expand_path("superclass_conditional_other_namespace/late", __dir__) if ARGV.any?
  begin
    class Kid < Late
    end
  rescue NameError => e
    p e.message, e.name
  end
end
module Other
  class Late
  end
end
p defined?(Never::Kid)
