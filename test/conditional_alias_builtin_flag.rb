# A user-defined respond_to? keeps the runtime flag intact.
class Unrelated
  def respond_to?(name, all) = all
end
class Array
  def alt = 1
  private :alt
  alias length alt if ARGV.empty?
end
def items
  puts :receiver
  []
end
def include_all
  puts :flag
  ARGV.empty?
end
p items.respond_to?(:length, include_all)
p [].respond_to?(:length, !ARGV.empty?)
p [].respond_to?(:length, nil)

class Integer
  def next_value = 1
  private :next_value
  alias succ next_value if ARGV.empty?
end
n = ARGV.empty? ? 1 : nil
p n.respond_to?(:succ, ARGV.empty?)
p n.respond_to?(:succ, !ARGV.empty?)

# A boxed builtin still evaluates the flag when its answer is fixed.
symbols = [:a]
p symbols.first.respond_to?(:id2name, include_all)
symbols.clear
p symbols.first.respond_to?(:id2name, include_all)

def check_private(present)
  value = :a if present
  p value.respond_to?(:initialize, include_all)
  p value.respond_to?(:puts, !include_all)
  items = [1] if present
  p items.respond_to?(:initialize, include_all)
end
check_private(true)
check_private(false)
