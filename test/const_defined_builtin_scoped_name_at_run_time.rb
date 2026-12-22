# const_defined? on a builtin with constants of its own, given a name only
# the run knows: the builtin's constants answer true, another's false
names = %w[WUNTRACED WNOHANG INFINITY SEEK_SET RDONLY PI SEPARATOR IGNORECASE NOPE]
pick = ->(n) { names.find { |x| x == n } }
p Process.const_defined?(pick.("WUNTRACED")), Process.const_defined?(pick.("WNOHANG"))
p Process.const_defined?(pick.("SEEK_SET")), Process.const_defined?(pick.("NOPE"))
p Float.const_defined?(pick.("INFINITY")), Float.const_defined?(pick.("PI"))
p Math.const_defined?(pick.("PI")), IO.const_defined?(pick.("SEEK_SET"))
p File.const_defined?(pick.("SEPARATOR")), File.const_defined?(pick.("RDONLY"))
p Regexp.const_defined?(pick.("IGNORECASE")), Regexp.const_defined?(pick.("INFINITY"))
p Process.const_defined?((Object.new; "WUNTRACED"))
