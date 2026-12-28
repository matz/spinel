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

# a class that the kernel names at run time
p Marshal.dump(FxKernel.given), Marshal.load(Marshal.dump(FxKernel.given)).equal?(FxKernel.given)
p FxKernel.loaded(FxKernel.dumped(FxKernel.given)).equal?(FxKernel.given), FxKernel.shown(FxKernel.given)

# a singleton class of the kernel, and a class that it makes at run time
p FxKernel.tag_singleton, FxKernel.string_singleton
p FxKernel.tag_singleton.equal?(FxKernel::Tag.singleton_class), FxKernel.tag_singleton.class
p FxKernel.shown(FxKernel.tag_singleton), FxKernel.shown(FxKernel.string_singleton)
[FxKernel.tag_singleton, FxKernel::Tag.singleton_class].each_with_index do |s, i|
  s.instance_variable_set(:"@x#{i}", i)
  p s.instance_variable_get(:@x0), s.instance_variables
end
p FxKernel.tag_singleton.instance_variables, FxKernel.string_singleton.instance_variables
p FxKernel.shown(Named), FxKernel.shown(Named.singleton_class)
[FxKernel.tag_singleton, FxKernel.string_singleton, Named.singleton_class, FxKernel.fresh].each do |k|
  [-> { Marshal.dump(k) }, -> { FxKernel.dumped(k) }].each do |dump|
    p dump.call
  rescue TypeError => e
    puts text(e.message)
  end
end
