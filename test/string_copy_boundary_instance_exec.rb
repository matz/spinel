# A String a global, an ivar or a block parameter hands to instance_exec.
class Box; def initialize; @tag = "T"; end; end
$g = +"g"
b = Box.new
b.instance_exec($g) { |t| t << @tag }
p $g
@i = +"i"
b.instance_exec(@i, $g) { |t, u| t << "1"; u << "2" }
p [@i, $g]
[+"a"].each { |x| b.instance_exec(x) { |t| t << "!" }; p x }
