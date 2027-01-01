# a program with method_added: the hook runs for a define_method whose value is read, or the define_method raises
class Hooked
  def self.method_added(name) = (@seen ||= []) << name
  def self.seen = @seen
  define_method(:first) { 0 }
  begin
    val = define_method(:tick) { 1 }
  rescue NotImplementedError
    val = :tick
    @seen << :tick
  end
  p val
end
p Hooked.seen
