require "tmpdir"

Dir.mktmpdir do |dir|
  f = File.join(dir, "empty.rb")
  File.write(f, "")

  module P
  end
  P.autoload(:Foo, f)
  p [P.const_defined?(:Foo), P.const_defined?(:Foo, false), defined?(P::Foo)]
  require f
  p [P.const_defined?(:Foo), P.const_defined?(:Foo, false), defined?(P::Foo)]

  class Base
    Bar = 1
  end
  class Sub < Base
  end
  Sub.autoload(:Bar, f)
  p [Sub.const_defined?(:Bar, false), Sub.const_defined?(:Bar, true), defined?(Sub::Bar), Sub::Bar]
  p [Sub.const_defined?(:Bar, false), Sub.const_defined?(:Bar, true), defined?(Sub::Bar)]

  f2 = File.join(dir, "empty2.rb")
  File.write(f2, "")
  class Sub2 < Base
  end
  Sub2.autoload(:Bar, f2)
  p [Sub2.const_defined?(:Bar, false), Sub2.const_defined?(:Bar, true), defined?(Sub2::Bar), Sub2::Bar]
  p [Sub2.const_defined?(:Bar, false), Sub2.const_defined?(:Bar, true), defined?(Sub2::Bar)]
end
