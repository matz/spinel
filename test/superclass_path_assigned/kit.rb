module Foo
  class Base
    def self.option(n) = puts("early #{n}")
    def self.fixed(n, v) = puts("early #{n} #{v}")
  end
end
module Kit
  module P
    autoload :Base, File.expand_path("kit/base", __dir__)
  end
  module Inner
    P = Foo
    autoload :Token, File.expand_path("kit/token", __dir__)
  end
end
