# A nested constant Ruby that is no module is the program's own.
module Foo
  Ruby = 3
  def self.t = Ruby::VERSION
  def self.v = Ruby
end
begin
  p Foo.t
rescue TypeError => e
  puts e.message
end
p Foo::Ruby, Foo.v
