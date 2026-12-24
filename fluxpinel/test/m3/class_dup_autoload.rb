# dup and clone of a class or a module with a pending autoload
require "tmpdir"
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError, ScriptError => e; "#{e.class} #{e.message[/\A[^
]*/][0, 160].gsub(/0x\h+/, "")}"; end).inspect}")
dir = Dir.mktmpdir
File.write(File.join(dir, "fx_zork.rb"), "module Au; class Zork; def z = 1; end; end")
File.write(File.join(dir, "fx_yack.rb"), "class Ac; Yack = 5; end")
$LOAD_PATH.unshift(dir)
module Au; autoload :Zork, "fx_zork"; X = 1; def self.m = 2; def i = 3; end
$d = Au.dup
t(1) { [$d.m, $d::X, $d.autoload?(:Zork), Au.autoload?(:Zork), $d.name, $d.constants.sort] }
t(2) { Au::Zork.new.z }
t(3) { $d::Zork }
t(4) { [$d.autoload?(:Zork), $d.const_defined?(:Zork)] }
class Ac; autoload :Yack, "fx_yack"; def self.k = Yack; end
c = Ac.clone
t(5) { [c.autoload?(:Yack), c.new.class == c, Ac.dup.autoload?(:Yack)] }
t(6) { [Ac.k, Ac::Yack] }
t(7) { 50.times { Au.dup }; GC.start; Au.dup::X }
module Au; autoload :Never, "fx_never"; end
t(8) { e = Au.dup; [e.autoload?(:Never), (e::Never rescue $!.class), e.autoload?(:Never), Au.autoload?(:Never)] }
Dir.children(dir).each { |f| File.delete(File.join(dir, f)) }
Dir.rmdir(dir)
