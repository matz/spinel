# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for by respond_to?, method_defined?, instance_methods and their kin
# A conditional definition in a builtin reopening must not cause a later
# `unless method_defined?` fallback to be folded away at compile time.
class String
  if ARGV.empty?
    def sp_cond_probe
      "from_cond"
    end
  end

  unless method_defined?(:sp_cond_probe)
    def sp_cond_probe
      "from_fallback"
    end
  end
end

puts "x".sp_cond_probe
