# A class_eval read as an argument defines its method before the next
# argument's alias snapshot runs: 1 before the expression, 2 after it.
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
