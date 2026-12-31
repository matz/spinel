module M
  def original = :old
  alias pick original
  alias saved pick unless ARGV.empty?
end
class C
  extend M
end
C.define_singleton_method(:method_missing) { |name, *args| [:missing, name] }
p C.saved
