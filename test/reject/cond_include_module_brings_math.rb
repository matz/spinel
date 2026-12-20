# spinel: reject-subclass: include of the module Mid, which brings the builtin module Math, under a condition
# An include under a run-time condition of a module of the program that
# brings a builtin module (Math here): refused, as an include of Math
# itself under the condition is.
module Mid
  include Math
end
class Deep
  include Mid if ARGV.empty?
end
p Deep::E
