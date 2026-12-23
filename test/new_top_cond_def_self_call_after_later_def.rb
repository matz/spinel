if ARGV.empty? then def g = 1 end
p g
def g = 2
class Z; def go2 = self.g; end
p Z.new.go2
