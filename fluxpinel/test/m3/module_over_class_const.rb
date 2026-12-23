# A module statement over a constant that is a class (and a class statement
# over a constant that is a module) raises TypeError, and the message names the
# earlier definition's line. The earlier definition may come from an autoload file.
require "tmpdir"

def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue TypeError => e
  puts "#{label}: TypeError: #{e.message.gsub(%r{\S*/}, "")}"
end

Dir.mktmpdir do |dir|
  File.write(File.join(dir, "ck.rb"), "class Ck; end\n")
  File.write(File.join(dir, "x3.rb"), "X3 = 5\n")
  File.write(File.join(dir, "mod.rb"), "module Mo; end\n")

  show("module over autoloaded class") do
    Object.autoload(:Ck, File.join(dir, "ck.rb"))
    eval("module Ck; end")
    :ok
  end

  show("module over autoloaded const") do
    Object.autoload(:X3, File.join(dir, "x3.rb"))
    eval("module X3; end")
    :ok
  end

  show("class over autoloaded module") do
    Object.autoload(:Mo, File.join(dir, "mod.rb"))
    eval("class Mo; end")
    :ok
  end
end

class Plain; end
show("module over plain class") { eval("module Plain; end"); :ok }

X4 = 5
show("module over plain const") { eval("module X4; end"); :ok }

module Holder
  class Inner; end
end
show("module over nested class") { eval("module Holder::Inner; end"); :ok }

module Good; end
show("module reopen") { eval("module Good; end"); :ok }
show("class over class") { eval("class Plain; end"); :ok }
