# spinel: reject-unsupported: unsupported call
# The nested class_eval registers a def whose installation the load record cannot order.
# CRuby sees 1 before the expression and 2 after the second snapshot.
class C
  def original = 1
  def self.snapshot
    alias_method :copied, :original
    nil
  end
end
C.snapshot
p C.new.copied
p C.class_eval { def original; 2; end }, C.snapshot
p C.new.copied
