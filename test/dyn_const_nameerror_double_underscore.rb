class Foo; def self.who = "top"; end
module Oth; class Foo; def self.who = "oth"; end; end
module Late; module Q__R; Foo = 3 if ARGV.size > 5; end; end
w = Late::Q__R
begin
  p w::Foo
rescue NameError => e
  puts e.message
end
