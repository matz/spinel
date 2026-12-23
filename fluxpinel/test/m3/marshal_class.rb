# Marshal.dump and Marshal.load of a class or a module, and a class whose constant is gone
module Mo; class In; end; end
p Marshal.load(Marshal.dump([String, Mo, Mo::In, Mo::In, Comparable, Float]))
p Marshal.dump(Mo::In), Marshal.dump(Kernel)
[Class.new, Module.new, Mo::In.singleton_class].each { |k| begin; Marshal.dump(k); rescue TypeError => e; puts e.message.sub(/0x\h+/, "0x"); end }
%w[c\x08Foo m\x0bString c\x07Mo c\x0cMo::Zip].each { |s| begin; p Marshal.load("\x04\x08" + eval("\"#{s}\"")); rescue ArgumentError => e; puts e.message; end }
class Rm; end; d = Marshal.dump(Rm.new); Object.send(:remove_const, :Rm)
begin; Marshal.load(d); rescue ArgumentError => e; puts e.message; end
class Rm; def new_one = 1; end; p Marshal.load(d).new_one
module Ns; class Pv; end; private_constant :Pv; X = Pv.new; end
p Marshal.load(Marshal.dump(Ns::X)).class
Zz = Rm; p Marshal.load("\x04\bo:\aZz\x00").class
begin; Marshal.load("\x04\bo:\x0aRm::Q\x00"); rescue ArgumentError => e; puts e.message; end
