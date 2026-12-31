class A
  def original = 42
  alias pick original
  alias saved pick unless ARGV.empty?
  define_method(:method_missing) { |name, *args| [:missing, name] }
end
p A.new.saved
