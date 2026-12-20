# The same method body runs before and after the spelling is interned.
# Compiling the text supplies the ID even if its first statement raises.
class DeferredRemoval
  def self.forget
    remove_method "late_eval_body_xyz"
  rescue NameError => e
    p e.name
  end
end

DeferredRemoval.forget
begin
  class DeferredRemoval
    class_eval("remove_method :absent; def body = :late_eval_body_xyz")
  end
rescue NameError => e
  p e.name
end
DeferredRemoval.forget
