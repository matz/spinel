# A kernel that has classes with no name (test/kernel/app.rb): how the other
# classes print. Only make test-host runs this file, and CRuby requires the
# kernel for its answer.

class Named; end
module Mod; end
def text(x) = x.to_s.gsub(/0x\h+/, "0x")

p Named, Mod, Named.new.class, [Named, Mod, String], FxKernel::Tag, FxKernel
puts "#{Named} #{Mod}", Named.name
p text(Named.new), text(Class.new), text(Module.new), text(Named.singleton_class)
begin
  Named.new.nope
rescue NoMethodError => e
  puts e.message
end
