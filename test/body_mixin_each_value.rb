# `LIST.each { |m| include m }` in a class body whose value is read (assigned,
# handed to a call, a receiver), or under an `if` there, mixes each module in,
# and answers the list.
module T1; def t1 = 1; end
module T2; def t2 = 2; end
D = [T2]
$c = true
class TJ; x = [T1].each { |m| include m }; p x; end
class TK; p(D.each { |m| include m }); end
class TL; y = [T1].each { |m| prepend m }.size; p y; end
class TM; [T1].each { |m| include m } if $c; end
class TN; @mods = (n = 1; [T1, T2].each { |m| include m }); def self.mods = @mods; end
p TJ.include?(T1), TJ.new.t1, TK.new.t2, TL.ancestors.first, TM.new.t1, TN.mods, TN.new.t2
