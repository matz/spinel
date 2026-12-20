# A class's own define_singleton_method answers the call in its class body
# in place of the builtin's; it defines through `super` when it runs, which
# Spinel does not follow, so no class method `w` is known: refused where
# it is called.
class K
  def self.define_singleton_method(n, &b)
    super
    (@log ||= []) << n
  end
  def self.log = @log
  define_singleton_method(:w) { 2 }
end
p K.w, K.log
