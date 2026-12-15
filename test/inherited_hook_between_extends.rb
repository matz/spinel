# A class made between two extends that each bring an inherited hook runs
# the hook in force where the class is made.
$log = []
module Hook
  def inherited(sub) = $log << [:hook, sub.name]
end
module Hook2
  def inherited(sub) = $log << [:hook2, sub.name]
end
class Y; extend Hook; end
class Z < Y; end
class Z1 < Z; end
class Z; extend Hook2; end
class Z2 < Z; end
class Y3 < Y; end
class Y4 < Y; end
if ARGV.empty?
  class K; extend Hook; end
else
  class K; extend Hook2; end
end
class K1 < K; end
p $log
