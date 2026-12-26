# A module whose only member is an included hook, included from a class
# method: the hook never ran. Refused now.
module M
  def self.included(base) = puts("included in #{base}")
end
class K
  def self.setup = include(M)
end
K.setup
