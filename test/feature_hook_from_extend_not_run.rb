# A module whose append_features an extend under a condition would give it:
# where the extend does not run, the include mixes the module in as
# Module's append_features does.
module Hook
  def append_features(base)
    puts "hook #{base}"
  end
end
module Feature
  extend Hook if ARGV.size > 5
  def hi = :hi
end
class B
  include Feature
end
p B.ancestors.include?(Feature), B.new.hi
if ARGV.size > 5
  module Other
    extend Hook
  end
end
module Other
end
class C
  include Other
end
p C.include?(Other)
