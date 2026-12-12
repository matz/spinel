# A builtin's own singleton answers a call that runs before the program's def of the name, for the names the tables
# tell: a block-taking function passes its block on, a presence test sees the builtin's method,
# and the NoMethodError for a name nothing defines is the builtin's raise.
def reg(&b) = Kernel.at_exit(&b).class
def sq(n) = Integer.sqrt(n)
def has = [Kernel.respond_to?(:puts), Kernel.singleton_methods.include?(:puts), Kernel.singleton_methods.include?(:format)]
def miss = (Kernel.zz rescue $!.class)
def root(x) = Math.sqrt(x)
p reg { }
p sq(17), has, miss, root(16.0)
def Kernel.at_exit = :own_at_exit
def Integer.sqrt(*) = :own_sqrt
def Kernel.puts(*) = :own_puts
def Kernel.format(*) = :own_format
def Kernel.zz = :own_zz
def Kernel.raise(*) = :own_raise
if ARGV.empty?
  def Math.sqrt(x) = :own_sqrt_cond
end
p reg { }, sq(17), has, miss, root(16.0)
