class A
  def original = 42
  alias pick original
  alias saved pick unless ARGV.empty?
  def fallback(name, *args) = [:missing, name]
  alias method_missing fallback
end
p A.new.saved
