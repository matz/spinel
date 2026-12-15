# --emit-rbs leaves out main's own singleton methods: `def self.k` at the top
# level is main's alone, not an Object#k every object answers, and RBS has no
# way to declare it.
def self.k = 1
def k = "obj"
p k
p Object.new.send(:k)
def self.helper(x) = x + 1
p helper(1)
