# An accessor of Forwardable is any code: a global, a class variable, a constant path, a call
require "forwardable"
def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message.lines.first.to_s.gsub(/0x\h+/, "X")[0, 100]}"; end
  puts "#{l} #{r.inspect}"
end
$sink = "sink"; $arr = [3, 1, 2]
module Pm; LIST = [1, 2]; def self.cur = "cur"; end
class A
  extend Forwardable
  K = "const"
  @@cv = "cvar"
  attr_reader :rd
  def initialize = (@iv = "ivar"; @rd = "reader"; @h = { a: [1, 2] })
  def meth = "meth"
  def arg(x = 1) = "arg#{x}"
  private def priv = "priv"
end
{
  global: [:def_delegators, :$sink, :size, :upcase], gfirst: [:def_delegator, :$arr, :first, :afirst], iv: [:def_delegator, :@iv, :size, :ivsize],
  cvar: [:def_delegators, :@@cv, :capitalize], const: [:def_delegator, :K, :size, :ksize], cpath: [:def_delegator, "Pm::LIST", :last, :plast],
  cur: [:def_delegator, "Pm.cur", :size, :cursize], h: [:def_delegator, "@h[:a]", :last, :hlast], sm: [:def_delegator, "self.meth", :size, :smsize],
  m: [:def_delegator, :meth, :size, :msize], priv: [:def_delegator, :priv, :size, :psize], arg: [:def_delegator, "arg(5)", :size, :argsize],
  self: [:def_delegator, :self, :class, :selfclass], dup: [:def_delegator, "@iv.dup", :<<, :app], rd: [:def_delegator, :rd, :sub], each: [:def_delegator, :@iv, :each_char, :chars2],
  nope: [:def_delegator, :$sink, :nope], at: [:def_delegator, :@iv, :[], :at], inst: [:instance_delegate, { [:length, :reverse] => :@iv, :strip => "Pm.cur" }], ret: [:def_delegator, :@iv, :size, :zz], ret2: [:def_delegators, :@iv, :size, :bytesize],
  str: [:def_delegator, "@iv", :size, :s2], strg: [:def_delegator, "$sink", :size, "s3"], strm: [:def_delegator, "meth", "size", "s4"],
}.each { |k, v| t("def #{k}") { A.send(*v) } }
a = A.new
%i[size upcase afirst ivsize capitalize ksize plast cursize hlast smsize msize psize argsize selfclass length reverse strip s2 s3 s4].each { |m| t(m) { a.send(m) } }
t(:app) { a.app("z") }
t(:sub) { a.sub("r", "R") }
t(:sub2) { a.sub(/r/) { "Q" } }
t(:chars2) { x = []; a.chars2 { |c| x << c }; x }
t(:nope) { a.nope }
t(:at) { a.at(0, 2) }
t(:owner) { [A.instance_method(:size).owner, A.public_method_defined?(:size), a.method(:size).arity] }
t(:lazy) { A.def_delegator(:$sink, :size, :lz); $sink = "changed!"; a.lz }
s = Object.new; s.extend(SingleForwardable); s.instance_variable_set(:@q, "qq")
t(:single) { s.def_delegator(:@q, :size); s.size }
t(:single2) { s.def_delegators(:$sink, :upcase); s.upcase }
t(:single3) { s.def_single_delegator("Pm.cur", :size, :cs); s.cs }
t(:single4) { s.single_delegate(%i[first last] => :$arr); [s.first, s.last] }
module Mf; extend SingleForwardable; end
t(:mod) { Mf.def_delegators(:$arr, :sort, :max); [Mf.sort, Mf.max] }
t(:mod2) { Mf.def_delegator("Pm::LIST", :first, :pf); Mf.pf }
t(:bang) { $arr2 = [2, 1]; x = Class.new { extend Forwardable; def_delegator :$arr2, :sort!; def_delegator :$arr2, :empty?; def_delegator :$arr2, :[]= }.new; x.sort!; x[0] = 9; [$arr2, x.empty?] }
t(:kw) { Class.new { extend Forwardable; def_delegator :tgt, :go; def tgt = Class.new { def go(a, b: 2, &c) = [a, b, c&.call] }.new }.new.go(1, b: 3) { 4 } }
t(:nil) { Class.new { extend Forwardable; def_delegator :@none, :size }.new.size }
t(:undef) { Class.new { extend Forwardable; def_delegator :missing, :size }.new.size }
t(:special) { A.def_delegators(:@iv, :__send__, :__id__, :size); a.__id__ == a.instance_variable_get(:@iv).__id__ }
