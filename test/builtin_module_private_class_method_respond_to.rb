# A builtin module function the program makes private on the module's
# class side is not answered by respond_to?, as CRuby does not.
module Math
  private_class_method :cbrt
end
p Math.respond_to?(:cbrt)
p Math.respond_to?(:cbrt, true)
p Math.respond_to?(:sqrt)
p((Math.cbrt(8) rescue $!.message))
n = :cbrt
n = :sqrt if ARGV.size > 9
p Math.respond_to?(n)
p Math.respond_to?(n, true)
include Math
p cbrt(8)
