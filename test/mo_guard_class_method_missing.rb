# Class-side method_missing on constant and dynamic Class values must not be
# masked by a guard class's mo_guard method moved onto Object.
class Regexp
  def only_re_pub = :re
end

class ClsMM
  def self.method_missing(m, *a) = [:cls_mm, m, a]
end

p ClsMM.only_re_pub
k = ARGV.empty? ? ClsMM : String
p k.only_re_pub
p(/a/.only_re_pub)

# A public prepend answers ahead of the guarded entry on Object's path.
class Regexp
  def shared_probe = :regexp
end
module Ahead
  def shared_probe = :module
end
class Object
  prepend Ahead
end
p ClsMM.shared_probe
p k.shared_probe
