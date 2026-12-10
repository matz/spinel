# Dynamic class-value respond_to? with a Boolean-only class-side override must
# preserve call-site availability (including conditional version cells) for
# literal method names on classes without an override.

class ABool
  def self.respond_to?(m, include_all = false)
    m == :magic
  end
end

class BSite; end

kb = (ARGV.size == 999 ? ABool : BSite)
ka = (ARGV.size == 999 ? BSite : ABool)

b1 = kb.respond_to?(:later)
b1s = kb.respond_to?("later")
a1 = ka.respond_to?(:later)
def BSite.later; :ok; end
b2 = kb.respond_to?(:later)
b2s = kb.respond_to?("later")
a2 = ka.respond_to?(:later)

c1 = kb.respond_to?(:cond_later)
if ARGV.size == 0
  def BSite.cond_later; :ok2; end
end
c2 = kb.respond_to?(:cond_later)

p [b1, b1s, a1, b2, b2s, a2, c1, c2, ka.respond_to?(:magic), kb.respond_to?(:magic)]

# Runtime include_all flag must select site-aware public vs all-visibility presence
class BSite
  def self.secret = :s
  private_class_method :secret
end

dyn_res = []
[false, true].each do |include_all|
  dyn_res << kb.respond_to?(:secret, include_all)
  dyn_res << kb.respond_to?(:later_secret, include_all)
end
class BSite
  def self.later_secret = :ls
  private_class_method :later_secret
end
[false, true].each do |include_all|
  dyn_res << kb.respond_to?(:later_secret, include_all)
end
p dyn_res
