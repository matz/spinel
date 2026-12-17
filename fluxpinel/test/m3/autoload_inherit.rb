module M
  autoload :Foo, "foo"
end

class C
  include M
end

class D < C
  autoload :Bar, "bar"
end

class E < D
end

p [C.autoload?(:Foo), M.autoload?(:Foo)]
p [C.autoload?(:Foo, true), C.autoload?(:Foo, false), M.autoload?(:Foo, false)]
p [E.autoload?(:Foo), E.autoload?(:Bar), E.autoload?(:Bar, false), D.autoload?(:Bar, false)]
p [C.autoload?("Foo"), C.autoload?(:Missing), C.autoload?(:Missing, false)]
p [C.autoload?(:Foo, nil), C.autoload?(:Foo, 1)]

# a constant that C defines does not hide the autoload of M
class C
  Foo = 1
end
p [C.autoload?(:Foo), C.autoload?(:Foo, false), M.autoload?(:Foo)]

# inside the file of an autoload of C2, C2.autoload? is nil, and M's is not
class C2
  include M
end

C2.autoload(:Foo, File.join(__dir__, "autoload_inherit", "loading.rb"))
C2::Foo
p $res

# a singleton class has the autoloads of its own constants
class P
  autoload :Bar, "bar"
end

class Q < P
end

p [Q.singleton_class.autoload?(:Bar), Q.singleton_class.autoload?(:Bar, false), Q.autoload?(:Bar)]
Q.singleton_class.autoload(:Baz, "baz")
p [Q.singleton_class.autoload?(:Baz), Q.autoload?(:Baz), Q.const_defined?(:Baz)]

# the search follows the constant lookup: the class, then its prepended
# modules
module PM
  autoload :Foo, "pm"
end

class PC
  prepend PM
  autoload :Foo, "pc"
end

class PD < PC
end

p [PC.autoload?(:Foo), PC.autoload?(:Foo, false), PD.autoload?(:Foo), PD.autoload?(:Foo, false), PM.autoload?(:Foo)]

# once the file is required, the autoload is gone for a subclass too; a
# file that raised stays pending
dir = File.join(__dir__, "autoload_inherit")
class RP
end

class RQ < RP
end

RP.autoload(:Foo, File.join(dir, "empty.rb"))
p [RP.autoload?(:Foo).end_with?("empty.rb"), RQ.autoload?(:Foo).end_with?("empty.rb")]
p require(File.join(dir, "empty.rb"))
p [RP.autoload?(:Foo), RP.autoload?(:Foo, false), RQ.autoload?(:Foo)]

RP.autoload(:Bar, File.join(dir, "raises.rb"))

begin
  require File.join(dir, "raises.rb")
rescue => e
  p e.message
end
p [RP.autoload?(:Bar).end_with?("raises.rb"), RQ.autoload?(:Bar).end_with?("raises.rb")]

# a feature name that $LOAD_PATH resolves, required with or without .rb;
# a name that resolves to nothing stays pending
$LOAD_PATH.unshift(File.join(dir, "lib"))
class BP
end

class BQ < BP
end

BP.autoload(:Foo, "bare_empty")
BP.autoload(:Bar, "bare_empty2")
BP.autoload(:Baz, "bare_missing")
p [BP.autoload?(:Foo), BQ.autoload?(:Foo), BP.autoload?(:Bar), BQ.autoload?(:Bar)]
p require("bare_empty")
p require("bare_empty2.rb")
p [BP.autoload?(:Foo), BQ.autoload?(:Foo), BP.autoload?(:Foo, false), BP.autoload?(:Bar), BQ.autoload?(:Bar)]
begin
  require "bare_missing"
rescue LoadError => e
  p e.class
end
p [BP.autoload?(:Baz), BQ.autoload?(:Baz)]
