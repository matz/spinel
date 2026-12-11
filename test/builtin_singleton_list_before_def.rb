# singleton_methods on a builtin before a program's def of the name lists the builtin's own singleton methods only
# (with false, not a superclass's: IO.read on File), never Class's or Module's instance methods (Module#name).
# defined? of a builtin's singleton at another count than a later public def takes answers the builtin's method.
def lm = [Math.singleton_methods(false).include?(:name), Math.singleton_methods.include?(:name), Math.respond_to?(:name)]
def lf = [File.singleton_methods(false).include?(:read), File.singleton_methods.include?(:read)]
def lp = [Process.singleton_methods(false).include?(:pid), Comparable.singleton_methods.include?(:name)]
def dk = defined?(Kernel.format)
p lm, lf, lp, dk
p Math.singleton_methods(false).include?(:name), Integer.singleton_methods(false).include?(:name)
def Math.name = "M"
def Integer.name = "I"
def File.read(*) = :r
def Process.pid = 1
if ARGV.empty?
  def Comparable.name = "C"
end
def Kernel.format(x, y) = "mine"
p lm, lf, lp, dk
p Math.singleton_methods(false).include?(:name), Integer.singleton_methods(false).include?(:name)
p Math.name, Kernel.format(1, 2)
