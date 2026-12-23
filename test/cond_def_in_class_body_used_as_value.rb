class K
  def self.foo = 1
  def bar = :k
end
z = [(class Z; if ARGV.empty? then def self.foo = 2 end; end; 0)]
p z, Z.foo
w = (class W; if ARGV.size > 99 then def self.foo = 3 end; end)
p w, (W.foo rescue $!.class)
p [(class Y; unless ARGV.size > 99 then def bar = :y end; end)]
p Y.new.bar
h = {k: (class X; if ARGV.empty? then def bar = :x end; end; 1)}
p h, X.new.bar
@g = [(class V; if ARGV.size > 99 then def bar = :v end; end; 2)]
p @g, (V.new.bar rescue $!.class)
$h = [(class U; if ARGV.size > 99 then def self.uu = :u end; end; 3)]
p $h, (U.uu rescue $!.class)
