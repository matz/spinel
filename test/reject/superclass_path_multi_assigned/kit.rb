module Foo
  class Base
    def self.option(n) = puts("early #{n}")
  end
end
module Kit
  module P
    autoload :Base, File.expand_path("kit/p_base", __dir__)
  end
  module Q
    autoload :Base, File.expand_path("kit/q_base", __dir__)
  end
  module Inner
    P, _ = Foo, 1
    autoload :Multi, File.expand_path("kit/multi", __dir__)
    autoload :Or, File.expand_path("kit/or", __dir__)
  end
  Inner::Q ||= Foo
end
