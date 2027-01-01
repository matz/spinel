module Label
  def label = 1
end
class Symbol
  include Label if ARGV.empty?
end

# Array#first supplies a boxed value. A conditional local also checks
# the scalar Symbol representation, including its nil sentinel.
symbols = [:a]
p symbols.first.respond_to?(:label)
symbols.clear
p symbols.first.respond_to?(:label)

def check_symbol(present)
  value = :a if present
  p value.respond_to?(:label)
  p value.respond_to?(:initialize)
  p value.respond_to?(:initialize, true)
  p value.respond_to?(:initialize, !present)
  p value.respond_to?(:id2name)
  p (value.respond_to?(:id2name) ? :symbol : :absent)
end
check_symbol(true)
check_symbol(false)
