# A missed constant raises the builtin NameError: the program's own
# NameError.new is not called for it.
class NameError
  def self.new(*) = RuntimeError.new("mine")
end
module M; X = 1; end
begin
  X
rescue StandardError => e
  p e.class, e.message
  p e.name if e.respond_to?(:name)
end
begin
  Nope
rescue StandardError => e
  p e.class, e.message
end
