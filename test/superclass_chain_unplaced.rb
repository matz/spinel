# A computed require that may run first keeps the files loaded after it out of the load order. A class statement runs
# after the file of its superclass also where that one has a superclass itself and calls its macros, so the whole chain
# is in order. (An `inherited` of another class of the name Base says nothing about this one, nor does the const_missing
# of the delegate library.)
require "delegate"
require_relative "superclass_chain_unplaced/loader"
module Other
  class Base
    def self.inherited(k)
      super
      puts "inherited #{k.name}"
    end
  end
end
class Sub < Other::Base; end
begin
  Loader.send(ARGV.fetch(0, "file"), ARGV.fetch(1, "no/such/file"))
rescue LoadError
  puts "no such file"
end
require_relative "superclass_chain_unplaced/kit"

t = Kit::Token.new(1)
t.size = 3
t.mid = 4
p t.size, t.mid, t.color, t.len, t.option, t.o
m = Kit::Mid.new
m.mid = 5
p m.mid, m.respond_to?(:size)
