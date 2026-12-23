# A singleton method the program defines on Struct or Data is inherited by
# a class whose superclass a Struct.new or Data.define builds, as any
# class method of a superclass is.
def Struct.saved(x) = x + 20
def Data.made = :made

class P < Struct.new(:x); end
class Q < Data.define(:a); end

p P.saved(1)
p Q.made
k = P
k = 5 if ARGV.size > 99
p k.saved(2)
