if ARGV.empty? then def g = 1 end
def g = 2
class Z; def go = g; def go2 = self.g rescue :nm; end
p Z.new.go
p Z.new.go2
