# A kernel that has classes with no name (test/kernel/app.rb): how the other
# classes print, and what Marshal.dump says to those with no name. Only make
# test-host runs this file, and CRuby requires the kernel for its answer.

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

3.times do |i|
  k = FxKernel.nameless(i)
  p k.class
  [-> { Marshal.dump(k) }, -> { Marshal.dump([i, k]) }, -> { FxKernel.dumped(k) }].each do |dump|
    p dump.call
  rescue TypeError => e
    puts text(e.message)
  end
end
