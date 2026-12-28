# A Symbol's =~ of the program's own answers, not the operand's
class Mc; def =~(o) = [:mc, o]; end
class Symbol; def =~(o) = :own; end
p :ab =~ Mc.new, :ab =~ /b/
s = :ab
p s =~ Mc.new
p "ab" =~ Mc.new
